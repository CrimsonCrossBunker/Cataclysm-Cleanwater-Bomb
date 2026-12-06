#include "domains/character/morale.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <numeric>
#include <set>
#include <string>
#include <utility>

#include "domains/character/body_part_set.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "domains/character/morale_split_internal.h"
#include "domains/systems/color.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/systems/localized_comparator.h"
#include "domains/systems/messages.h"
#include "domains/character/morale_types.h"
#include "domains/systems/output_text.h"
#include "domains/map/point.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/items/item_armor_ops.h"

static const morale_type morale_perm_badtemper( "morale_perm_badtemper" );
static const morale_type morale_perm_constrained( "morale_perm_constrained" );
static const morale_type morale_perm_debug( "morale_perm_debug" );
static const morale_type morale_perm_filthy( "morale_perm_filthy" );
static const morale_type morale_perm_masochist( "morale_perm_masochist" );
static const morale_type morale_perm_numb( "morale_perm_numb" );
static const morale_type morale_perm_emotionalvolatility( "morale_perm_emotionalvolatility" );
static const morale_type morale_perm_emotionalflatness( "morale_perm_emotionalflatness" );
static const morale_type morale_perm_optimist( "morale_perm_optimist" );
static const morale_type morale_perm_radiophile( "morale_perm_radiophile" );
static const trait_id trait_BADTEMPER( "BADTEMPER" );
static const trait_id trait_CENOBITE( "CENOBITE" );
static const trait_id trait_CHLOROMORPH( "CHLOROMORPH" );
static const trait_id trait_FLOWERS( "FLOWERS" );
static const trait_id trait_LEAVES2( "LEAVES2" );
static const trait_id trait_LEAVES3( "LEAVES3" );
static const trait_id trait_MASOCHIST( "MASOCHIST" );
static const trait_id trait_MASOCHIST_MED( "MASOCHIST_MED" );
static const trait_id trait_NUMB( "NUMB" );
static const trait_id trait_EMOTIONALVOLATILITY( "EMOTIONALVOLATILITY" );
static const trait_id trait_EMOTIONALFLATNESS( "EMOTIONALFLATNESS" );
static const trait_id trait_OPTIMISTIC( "OPTIMISTIC" );
static const trait_id trait_RADIOPHILE( "RADIOPHILE" );
static const trait_id trait_ROOTS1( "ROOTS1" );
static const trait_id trait_ROOTS2( "ROOTS2" );
static const trait_id trait_ROOTS3( "ROOTS3" );
static const trait_id trait_VANITY( "VANITY" );

namespace
{

bool is_permanent_morale( const morale_type &id )
{
    static const std::set<morale_type> permanent_morale = {{
            morale_perm_optimist,
            morale_perm_badtemper,
            morale_perm_numb,
            morale_perm_emotionalvolatility,
            morale_perm_emotionalflatness,
            morale_perm_masochist,
            morale_perm_constrained,
            morale_perm_filthy,
            morale_perm_debug,
            morale_perm_radiophile
        }
    };

    return permanent_morale.count( id ) != 0;
}

} // namespace

static double operator * ( double morale, const morale_mult &mult )
{
    return morale * ( ( morale >= 0.0 ) ? mult.good : mult.bad );
}

static int operator *= ( int &morale, const morale_mult &mult )
{
    morale = morale * mult;
    return morale;
}

// Commonly used morale multipliers
namespace morale_mults
{
// Optimistic characters focus on the good things in life,
// and downplay the bad things.
static const morale_mult optimist( 1.2, 0.8 );
// Again, those grouchy Bad-Tempered folks always focus on the negative.
// They can't handle positive things as well.  They're No Fun.  D:
static const morale_mult badtemper( 0.8, 1.2 );
// Numb characters have trouble feeling anything
static const morale_mult numb( 0.25, 0.25 );
// Emotional trait will apply the multiplication or division of 2.
static const morale_mult emotionalvolatility( 2, 2 );
static const morale_mult emotionalflatness( 0.5, 0.5 );
// Prozac reduces overall negative morale by 75%.
static const morale_mult prozac( 1.0, 0.25 );
// The bad prozac effect reduces good morale by 75%.
static const morale_mult prozac_bad( 0.25, 1.0 );
} // namespace morale_mults

std::string player_morale::morale_point::get_name() const
{
    return type.obj().describe( item_type );
}

int player_morale::morale_point::get_net_bonus() const
{
    return bonus * ( ( !is_permanent() && age > decay_start ) ?
                     logarithmic_range( to_turns<int>( decay_start ), to_turns<int>( duration ),
                                        to_turns<int>( age ) ) : 1 );
}

int player_morale::morale_point::get_net_bonus( const morale_mult &mult ) const
{
    return get_net_bonus() * mult;
}

bool player_morale::morale_point::is_expired() const
{
    // Zero morale bonuses will be shown occasionally anyway
    return ( !is_permanent() && age >= duration ) || bonus == 0;
}

bool player_morale::morale_point::is_permanent() const
{
    return ( duration == 0_turns );
}

bool player_morale::morale_point::matches( const morale_type &_type, const itype *_item_type ) const
{
    return ( _type == type ) && ( _item_type == nullptr || _item_type == item_type );
}

bool player_morale::morale_point::matches( const morale_point &mp ) const
{
    return ( type == mp.type ) && ( item_type == mp.item_type );
}

void player_morale::morale_point::add( const int new_bonus, const int new_max_bonus,
                                       time_duration new_duration, time_duration new_decay_start, bool new_cap )
{
    new_duration = std::max( 0_turns, new_duration );
    new_decay_start = std::max( 0_turns, new_decay_start );

    const bool same_sign = ( bonus > 0 ) == ( new_max_bonus > 0 );

    if( new_cap || new_duration == 0_turns ) {
        duration = new_duration;
        decay_start = new_decay_start;
    } else {
        duration = pick_time( duration, new_duration, same_sign );
        decay_start = pick_time( decay_start, new_decay_start, same_sign );
    }

    int sqrt_of_sum_of_squares;
    if( new_duration == 0_turns ) {
        sqrt_of_sum_of_squares = new_bonus;
    } else if( new_cap || !same_sign ) {
        // If the morale bonus is capped apply the full bonus
        // This is because some morale types build up slowly to a cap over time (e.g. morale_wet)
        // If the new bonus is opposing apply the full bonus
        sqrt_of_sum_of_squares = get_net_bonus() + new_bonus;
    } else {
        // Otherwise use the sqrt of sum of squares to nerf stacking
        sqrt_of_sum_of_squares = std::pow( get_net_bonus(), 2 ) + std::pow( new_bonus, 2 );
        sqrt_of_sum_of_squares = std::sqrt( sqrt_of_sum_of_squares );
        sqrt_of_sum_of_squares *= sgn( bonus );
    }

    bonus = normalize_bonus( sqrt_of_sum_of_squares, new_max_bonus, new_cap );
    age = 0_turns; // Brand new. The assignment should stay below get_net_bonus() and pick_time().
}

time_duration player_morale::morale_point::pick_time( const time_duration &current_time,
        const time_duration &new_time, bool same_sign ) const
{
    const time_duration remaining_time = current_time - age;
    return ( remaining_time <= new_time && same_sign ) ? new_time : remaining_time;
}

void player_morale::morale_point::set_percent_contribution( double contribution )
{
    percent_contribution = contribution;
}

double player_morale::morale_point::get_percent_contribution() const
{
    return percent_contribution;
}
void player_morale::morale_point::decay( const time_duration &ticks )
{
    if( ticks < 0_turns ) {
        debugmsg( "The function called with negative ticks %d.", to_turns<int>( ticks ) );
        return;
    }

    age += ticks;
}

int player_morale::morale_point::normalize_bonus( int bonus, int max_bonus, bool capped ) const
{
    return ( std::abs( bonus ) > std::abs( max_bonus ) && ( max_bonus != 0 ||
            capped ) ) ? max_bonus : bonus;
}

bool player_morale::mutation_data::get_active() const
{
    return active;
}

void player_morale::mutation_data::set_active( player_morale *sender, bool new_active )
{
    if( active != new_active ) {
        active = new_active;
        if( active ) {
            on_gain( sender );
        } else {
            on_loss( sender );
        }
    }
}

void player_morale::mutation_data::clear()
{
    active = false;
}

player_morale::player_morale() :
    level( 0 ),
    level_is_valid( false ),
    took_prozac( false ),
    took_prozac_bad( false ),
    perceived_pain( 0 ),
    radiation( 0 )
{
    // Cannot use 'this' because the object is copyable
    const auto set_optimist = []( player_morale * pm, int bonus ) {
        pm->set_permanent( morale_perm_optimist, bonus, nullptr );
    };
    const auto set_badtemper = []( player_morale * pm, int bonus ) {
        pm->set_permanent( morale_perm_badtemper, bonus, nullptr );
    };
    const auto set_numb = []( player_morale * pm, int bonus ) {
        pm->set_permanent( morale_perm_numb, bonus, nullptr );
    };
    const auto set_emotionalvolatility = []( player_morale * pm, int bonus ) {
        pm->set_permanent( morale_perm_emotionalvolatility, bonus, nullptr );
    };
    const auto set_emotionalflatness = []( player_morale * pm, int bonus ) {
        pm->set_permanent( morale_perm_emotionalflatness, bonus, nullptr );
    };
    const auto update_constrained = []( player_morale * pm ) {
        pm->update_constrained_penalty();
    };
    const auto update_masochist = []( player_morale * pm ) {
        pm->update_masochist_bonus();
    };
    const auto update_radiophile = []( player_morale * pm ) {
        pm->update_radiophile_bonus();
    };

    mutations[trait_OPTIMISTIC] =
    mutation_data( [set_optimist]( player_morale * pm ) {
        set_optimist( pm, 9 );
    },
    [set_optimist]( player_morale * pm ) {
        set_optimist( pm, 0 );
    } );
    mutations[trait_BADTEMPER] =
    mutation_data( [set_badtemper]( player_morale * pm ) {
        set_badtemper( pm, -9 );
    },
    [set_badtemper]( player_morale * pm ) {
        set_badtemper( pm, 0 );
    } );
    mutations[trait_NUMB] =
    mutation_data( [set_numb]( player_morale * pm ) {
        set_numb( pm, -1 );
    },
    [set_numb]( player_morale * pm ) {
        set_numb( pm, 0 );
    } );
    mutations[trait_EMOTIONALVOLATILITY] =
    mutation_data( [set_emotionalvolatility]( player_morale * pm ) {
        set_emotionalvolatility( pm, 1 );
    },
    [set_emotionalvolatility]( player_morale * pm ) {
        set_emotionalvolatility( pm, 0 );
    } );
    mutations[trait_EMOTIONALFLATNESS] =
    mutation_data( [set_emotionalflatness]( player_morale * pm ) {
        set_emotionalflatness( pm, -1 );
    },
    [set_emotionalflatness]( player_morale * pm ) {
        set_emotionalflatness( pm, 0 );
    } );
    mutations[trait_FLOWERS]       = mutation_data( update_constrained );
    mutations[trait_ROOTS1]        = mutation_data( update_constrained );
    mutations[trait_ROOTS2]        = mutation_data( update_constrained );
    mutations[trait_ROOTS3]        = mutation_data( update_constrained );
    mutations[trait_CHLOROMORPH]   = mutation_data( update_constrained );
    mutations[trait_LEAVES2]       = mutation_data( update_constrained );
    mutations[trait_LEAVES3]       = mutation_data( update_constrained );
    mutations[trait_MASOCHIST]     = mutation_data( update_masochist );
    mutations[trait_MASOCHIST_MED] = mutation_data( update_masochist );
    mutations[trait_CENOBITE]      = mutation_data( update_masochist );
    mutations[trait_RADIOPHILE]    = mutation_data( update_radiophile );
    mutations[trait_VANITY]        = mutation_data( update_constrained );
}

void player_morale::add( const morale_type &type, int bonus, int max_bonus,
                         const time_duration &duration, const time_duration &decay_start,
                         bool capped, const itype *item_type )
{
    if( ( duration == 0_turns ) && !is_permanent_morale( type ) ) {
        debugmsg( "Tried to set a non-permanent morale \"%s\" as permanent.",
                  type.obj().describe( item_type ) );
        return;
    }

    for( player_morale::morale_point &m : points ) {
        if( m.matches( type, item_type ) ) {
            const int prev_bonus = m.get_net_bonus();

            m.add( bonus, max_bonus, duration, decay_start, capped );

            if( m.is_expired() ) {
                remove_expired();
            } else if( m.get_net_bonus() != prev_bonus ) {
                invalidate();
            }

            return;
        }
    }

    morale_point new_morale( type, item_type, bonus, max_bonus, duration, decay_start, capped );

    if( !new_morale.is_expired() ) {
        points.push_back( new_morale );
        invalidate();
    }
}

void player_morale::set_permanent( const morale_type &type, int bonus, const itype *item_type )
{
    add( type, bonus, bonus, 0_turns, 0_turns, true, item_type );
}

int player_morale::has( const morale_type &type, const itype *item_type ) const
{
    for( const morale_point &m : points ) {
        if( m.matches( type, item_type ) ) {
            return m.get_net_bonus();
        }
    }
    return 0;
}

void player_morale::remove_if( const std::function<bool( const morale_point & )> &func )
{
    const auto new_end = std::remove_if( points.begin(), points.end(), func );

    if( new_end != points.end() ) {
        points.erase( new_end, points.end() );
        invalidate();
    }
}

void player_morale::remove( const morale_type &type, const itype *item_type )
{
    remove_if( [ type, item_type ]( const morale_point & m ) -> bool {
        return m.matches( type, item_type );
    } );

}

void player_morale::remove_expired()
{
    remove_if( []( const morale_point & m ) -> bool {
        return m.is_expired();
    } );
}

std::string player_morale::to_string_writable()
{
    std::string str;
    for( const morale_point mp : points ) {
        str += string_format( "point: %s, net_bonus: %s\n", mp.get_name(), mp.get_net_bonus() );
    }
    return str;
}

morale_mult player_morale::get_temper_mult() const
{
    morale_mult mult;

    if( has( morale_perm_optimist ) ) {
        mult *= morale_mults::optimist;
    }
    if( has( morale_perm_badtemper ) ) {
        mult *= morale_mults::badtemper;
    }
    if( has( morale_perm_numb ) ) {
        mult *= morale_mults::numb;
    }
    if( has( morale_perm_emotionalvolatility ) ) {
        mult *= morale_mults::emotionalvolatility;
    }
    if( has( morale_perm_emotionalflatness ) ) {
        mult *= morale_mults::emotionalflatness;
    }

    return mult;
}

void player_morale::calculate_percentage()
{
    const morale_mult mult = get_temper_mult();

    int sum_of_positive_squares = 0;
    int sum_of_negative_squares = 0;

    for( player_morale::morale_point &m : points ) {
        const int bonus = m.get_net_bonus( mult );
        if( bonus > 0 ) {
            sum_of_positive_squares += std::pow( bonus, 2 );
        } else {
            sum_of_negative_squares += std::pow( bonus, 2 );
        }
    }

    for( player_morale::morale_point &m : points ) {
        const int bonus = m.get_net_bonus( mult );
        if( bonus > 0 ) {
            m.set_percent_contribution( ( std::pow( bonus, 2 ) / sum_of_positive_squares ) * 100 );
        } else {
            m.set_percent_contribution( ( std::pow( bonus, 2 ) / sum_of_negative_squares ) * 100 );
        }
    }
}

int player_morale::get_total_negative_value() const
{
    const morale_mult mult = get_temper_mult();
    int sum = 0;
    for( const morale_point &m : points ) {
        const int bonus = m.get_net_bonus( mult );
        if( bonus < 0 ) {
            sum += std::pow( bonus, 2 );
        }
    }
    return std::sqrt( sum );
}

int player_morale::get_perceived_pain() const
{
    return perceived_pain;
}

int player_morale::get_total_positive_value() const
{
    const morale_mult mult = get_temper_mult();
    int sum = 0;
    for( const morale_point &m : points ) {
        const int bonus = m.get_net_bonus( mult );
        if( bonus > 0 ) {
            sum += std::pow( bonus, 2 );
        }

    }
    return std::sqrt( sum );
}

int player_morale::get_level() const
{
    if( !level_is_valid ) {
        const morale_mult mult = get_temper_mult();

        int sum_of_positive_squares = 0;
        int sum_of_negative_squares = 0;

        for( const morale_point &m : points ) {
            const int bonus = m.get_net_bonus( mult );
            if( bonus > 0 ) {
                sum_of_positive_squares += std::pow( bonus, 2 );
            } else {
                sum_of_negative_squares += std::pow( bonus, 2 );
            }
        }

        level = std::sqrt( sum_of_positive_squares ) - std::sqrt( sum_of_negative_squares );

        if( took_prozac ) {
            level *= morale_mults::prozac;
            if( took_prozac_bad ) {
                level *= morale_mults::prozac_bad;
            }
        }

        level_is_valid = true;
    }

    return level;
}
