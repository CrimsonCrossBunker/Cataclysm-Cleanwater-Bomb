#include "domains/creatures/creature.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <utility>

#include "domains/character/bodypart.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/debug.h"
#include "domains/systems/global_vars.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"

// Methods for setting/getting misc key/value pairs.
void Creature::set_value( const std::string &key, diag_value value )
{
    values[ key ] = std::move( value );
    ++values_revision_;
}

void Creature::remove_value( const std::string &key )
{
    values.erase( key );
    ++values_revision_;
}

diag_value const &Creature::get_value( const std::string &key ) const
{
    return global_variables::_common_get_value( key, values );
}

diag_value const *Creature::maybe_get_value( const std::string &key ) const
{
    return global_variables::_common_maybe_get_value( key, values );
}

void Creature::clear_values()
{
    values.clear();
    ++values_revision_;
}

global_variables::impl_t &Creature::get_values()
{
    ++values_revision_;
    return values;
}

int Creature::mod_pain( int npain, const bodypart_id /* bp */ )
{
    mod_pain_noresist( npain );
    return npain;
}

void Creature::mod_pain_noresist( int npain )
{
    set_pain( pain + npain );
}

void Creature::set_pain( int npain )
{
    npain = std::max( npain, 0 );
    if( pain != npain ) {
        pain = npain;
        on_stat_change( "pain", pain );
    }
}

int Creature::get_pain() const
{
    return pain;
}

int Creature::get_perceived_pain() const
{
    return get_pain();
}

int Creature::get_moves() const
{
    return moves;
}
void Creature::mod_moves( int nmoves )
{
    moves += nmoves;
}
void Creature::set_moves( int nmoves )
{
    moves = nmoves;
}

int Creature::get_num_blocks() const
{
    return num_blocks + num_blocks_bonus;
}

int Creature::get_num_dodges() const
{
    return num_dodges + num_dodges_bonus;
}

int Creature::get_num_free_dodges() const
{
    return num_free_dodges;
}

int Creature::get_num_blocks_bonus() const
{
    return num_blocks_bonus;
}

int Creature::get_num_dodges_bonus() const
{
    return num_dodges_bonus;
}

int Creature::get_num_blocks_base() const
{
    return num_blocks;
}

int Creature::get_num_dodges_base() const
{
    return num_dodges;
}

// currently this is expected to be overridden to actually have use
int Creature::get_env_resist( bodypart_id ) const
{
    return 0;
}
int Creature::get_armor_res( const damage_type_id &dt, bodypart_id ) const
{
    return get_armor_res_bonus( dt );
}
int Creature::get_armor_res_base( const damage_type_id &dt, bodypart_id ) const
{
    return get_armor_res_bonus( dt );
}
int Creature::get_armor_res_bonus( const damage_type_id &dt ) const
{
    auto iter = armor_bonus.find( dt );
    return iter == armor_bonus.end() ? 0 : std::round( iter->second );
}

int Creature::get_spell_resist() const
{
    // TODO: add spell resistance to monsters, then make this pure virtual
    return 0;
}

int Creature::get_speed() const
{
    return get_speed_base() + get_speed_bonus();
}

int Creature::get_eff_per() const
{
    return 0;
}

float Creature::get_dodge() const
{
    return get_dodge_base() + get_dodge_bonus();
}
float Creature::get_hit() const
{
    return get_hit_base() + get_hit_bonus();
}

int Creature::get_speed_base() const
{
    return speed_base;
}
int Creature::get_speed_bonus() const
{
    return speed_bonus;
}
float Creature::get_dodge_bonus() const
{
    return dodge_bonus;
}
int Creature::get_block_bonus() const
{
    return block_bonus; //base is 0
}
float Creature::get_hit_bonus() const
{
    return hit_bonus; //base is 0
}
int Creature::get_bash_bonus() const
{
    return bash_bonus;
}
int Creature::get_cut_bonus() const
{
    return cut_bonus;
}

float Creature::get_bash_mult() const
{
    return bash_mult;
}
float Creature::get_cut_mult() const
{
    return cut_mult;
}

bool Creature::get_melee_quiet() const
{
    return melee_quiet;
}

int Creature::get_throw_resist() const
{
    return throw_resist;
}

void Creature::mod_stat( const std::string &stat, float modifier )
{
    if( stat == "speed" ) {
        mod_speed_bonus( modifier );
    } else if( stat == "dodge" ) {
        mod_dodge_bonus( modifier );
    } else if( stat == "block" ) {
        mod_block_bonus( modifier );
    } else if( stat == "hit" ) {
        mod_hit_bonus( modifier );
    } else if( stat == "bash" ) {
        mod_bash_bonus( modifier );
    } else if( stat == "cut" ) {
        mod_cut_bonus( modifier );
    } else if( stat == "pain" ) {
        mod_pain( modifier );
    } else if( stat == "moves" ) {
        mod_moves( modifier );
    } else {
        debugmsg( "Tried to modify a nonexistent stat %s.", stat.c_str() );
    }
}

void Creature::set_num_blocks_bonus( int nblocks )
{
    num_blocks_bonus = nblocks;
}

void Creature::mod_num_blocks_bonus( int nblocks )
{
    num_blocks_bonus += nblocks;
}

void Creature::mod_num_dodges_bonus( int ndodges )
{
    num_dodges_bonus += ndodges;
}

void Creature::set_armor_res_bonus( int narm, const damage_type_id &dt )
{
    armor_bonus[dt] = narm;
}

void Creature::set_speed_base( int nspeed )
{
    speed_base = nspeed;
}
void Creature::set_speed_bonus( int nspeed )
{
    speed_bonus = nspeed;
}
void Creature::set_dodge_bonus( float ndodge )
{
    dodge_bonus = ndodge;
}

void Creature::set_block_bonus( int nblock )
{
    block_bonus = nblock;
}
void Creature::set_hit_bonus( float nhit )
{
    hit_bonus = nhit;
}
void Creature::set_bash_bonus( int nbash )
{
    bash_bonus = nbash;
}
void Creature::set_cut_bonus( int ncut )
{
    cut_bonus = ncut;
}
void Creature::mod_speed_bonus( int nspeed )
{
    speed_bonus += nspeed;
}
void Creature::mod_dodge_bonus( float ndodge )
{
    dodge_bonus += ndodge;
}
void Creature::mod_block_bonus( int nblock )
{
    block_bonus += nblock;
}
void Creature::mod_hit_bonus( float nhit )
{
    hit_bonus += nhit;
}
void Creature::mod_bash_bonus( int nbash )
{
    bash_bonus += nbash;
}
void Creature::mod_cut_bonus( int ncut )
{
    cut_bonus += ncut;
}
void Creature::mod_size_bonus( int nsize )
{
    nsize = clamp( nsize, creature_size::tiny - get_size(), creature_size::huge - get_size() );
    size_bonus += nsize;
}

void Creature::set_bash_mult( float nbashmult )
{
    bash_mult = nbashmult;
}
void Creature::set_cut_mult( float ncutmult )
{
    cut_mult = ncutmult;
}

void Creature::set_melee_quiet( bool nquiet )
{
    melee_quiet = nquiet;
}
void Creature::set_throw_resist( int nthrowres )
{
    throw_resist = nthrowres;
}

units::mass Creature::weight_capacity() const
{
    units::mass base_carry = 13_kilogram;
    switch( get_size() ) {
        case creature_size::tiny:
            base_carry /= 4;
            break;
        case creature_size::small:
            base_carry /= 2;
            break;
        case creature_size::medium:
        default:
            break;
        case creature_size::large:
            base_carry *= 2;
            break;
        case creature_size::huge:
            base_carry *= 4;
            break;
    }

    return base_carry;
}

void creature_hooks::add_msg_if_player( const translation &msg ) const
{
    add_msg_if_player( msg.translated() );
}

void creature_hooks::add_msg_if_player( const game_message_params &params,
                                        const translation &msg ) const
{
    add_msg_if_player( params, msg.translated() );
}

void creature_hooks::add_msg_if_npc( const translation &msg ) const
{
    add_msg_if_npc( msg.translated() );
}

void creature_hooks::add_msg_if_npc( const game_message_params &params,
                                     const translation &msg ) const
{
    add_msg_if_npc( params, msg.translated() );
}

void creature_hooks::add_msg_player_or_npc( const translation &pc, const translation &npc ) const
{
    add_msg_player_or_npc( pc.translated(), npc.translated() );
}

void creature_hooks::add_msg_player_or_npc( const game_message_params &params,
        const translation &pc, const translation &npc ) const
{
    add_msg_player_or_npc( params, pc.translated(), npc.translated() );
}

void creature_hooks::add_msg_player_or_say( const translation &pc, const translation &npc ) const
{
    add_msg_player_or_say( pc.translated(), npc.translated() );
}

void creature_hooks::add_msg_player_or_say( const game_message_params &params,
        const translation &pc, const translation &npc ) const
{
    add_msg_player_or_say( params, pc.translated(), npc.translated() );
}
