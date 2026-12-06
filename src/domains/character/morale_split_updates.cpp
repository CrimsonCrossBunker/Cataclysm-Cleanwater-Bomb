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

static const efftype_id effect_cold( "cold" );
static const efftype_id effect_hot( "hot" );
static const efftype_id effect_took_prozac( "took_prozac" );
static const efftype_id effect_took_prozac_bad( "took_prozac_bad" );
static const flag_id json_flag_FILTHY( "FILTHY" );
static const flag_id json_flag_INTEGRATED( "INTEGRATED" );
static const json_character_flag json_flag_HEAT_IMMUNE( "HEAT_IMMUNE" );
static const morale_type morale_cold( "morale_cold" );
static const morale_type morale_hot( "morale_hot" );
static const morale_type morale_perm_constrained( "morale_perm_constrained" );
static const morale_type morale_perm_filthy( "morale_perm_filthy" );
static const morale_type morale_perm_masochist( "morale_perm_masochist" );
static const morale_type morale_perm_radiophile( "morale_perm_radiophile" );
static const trait_id trait_CENOBITE( "CENOBITE" );
static const trait_id trait_CHLOROMORPH( "CHLOROMORPH" );
static const trait_id trait_FLOWERS( "FLOWERS" );
static const trait_id trait_LEAVES2( "LEAVES2" );
static const trait_id trait_LEAVES3( "LEAVES3" );
static const trait_id trait_MASOCHIST( "MASOCHIST" );
static const trait_id trait_MASOCHIST_MED( "MASOCHIST_MED" );
static const trait_id trait_RADIOPHILE( "RADIOPHILE" );
static const trait_id trait_ROOTS1( "ROOTS1" );
static const trait_id trait_ROOTS2( "ROOTS2" );
static const trait_id trait_ROOTS3( "ROOTS3" );
static const trait_id trait_VANITY( "VANITY" );

void player_morale::decay( const Character &guy, const time_duration &ticks )
{
    const auto do_decay = [ &ticks ]( morale_point & m ) {
        m.decay( ticks );
    };

    std::for_each( points.begin(), points.end(), do_decay );
    remove_expired();
    update_bodytemp_penalty( &guy, ticks );
    invalidate();
}

bool player_morale::consistent_with( const player_morale &morale ) const
{
    const auto test_points = []( const player_morale & lhs, const player_morale & rhs ) {
        for( const player_morale::morale_point &lhp : lhs.points ) {
            if( !lhp.is_permanent() ) {
                continue;
            }

            const auto iter = std::find_if( rhs.points.begin(), rhs.points.end(),
            [ &lhp ]( const morale_point & rhp ) {
                return lhp.matches( rhp );
            } );

            if( iter == rhs.points.end() || lhp.get_net_bonus() != iter->get_net_bonus() ) {
                // This is an expected, self-correcting condition: check_and_recover_morale()
                // calls sync_permanent() right after to fix the drift. Use a quiet debug log
                // (matching that caller) instead of a disruptive debugmsg popup.
                add_msg_debug( debugmode::DF_CHARACTER, "Morale \"%s\" is inconsistent.",
                               lhp.get_name() );
                return false;
            }
        }

        return true;
    };

    if( took_prozac != morale.took_prozac ) {
        add_msg_debug( debugmode::DF_CHARACTER, "player_morale::took_prozac is inconsistent." );
        return false;
    } else if( took_prozac_bad != morale.took_prozac_bad ) {
        add_msg_debug( debugmode::DF_CHARACTER, "player_morale::took_prozac (bad) is inconsistent." );
        return false;
    } else if( perceived_pain != morale.perceived_pain ) {
        add_msg_debug( debugmode::DF_CHARACTER, "player_morale::perceived_pain is inconsistent." );
        return false;
    } else if( radiation != morale.radiation ) {
        add_msg_debug( debugmode::DF_CHARACTER, "player_morale::radiation is inconsistent." );
        return false;
    }

    return test_points( *this, morale ) && test_points( morale, *this );
}

void player_morale::sync_permanent( const player_morale &reference )
{
    // Remove all permanent points, keep temporaries
    const auto new_end = std::remove_if( points.begin(), points.end(),
    []( const morale_point & mp ) {
        return mp.is_permanent();
    } );
    points.erase( new_end, points.end() );

    // Copy permanent points from reference
    for( const morale_point &mp : reference.points ) {
        if( mp.is_permanent() ) {
            points.push_back( mp );
        }
    }

    // Sync non-point state that consistent_with() checks
    took_prozac = reference.took_prozac;
    took_prozac_bad = reference.took_prozac_bad;
    perceived_pain = reference.perceived_pain;
    radiation = reference.radiation;

    // Sync mutation and body part state for correct future updates
    body_parts = reference.body_parts;
    no_body_part = reference.no_body_part;
    mutations = reference.mutations;

    invalidate();
}

void player_morale::clear()
{
    points.clear();
    no_body_part = body_part_data();
    body_parts.clear();
    for( auto &m : mutations ) {
        m.second.clear();
    }
    took_prozac = false;
    took_prozac_bad = false;

    invalidate();
}

void player_morale::invalidate()
{
    level_is_valid = false;
}

bool player_morale::has_mutation( const trait_id &mid )
{
    const auto &mutation = mutations.find( mid );
    return ( mutation != mutations.end() && mutation->second.get_active() );
}

bool player_morale::has_flag( const Character *const guy, const json_character_flag &flag )
{
    return guy != nullptr && guy->has_flag( flag );
}

void player_morale::set_mutation( const trait_id &mid, bool active )
{
    const auto &mutation = mutations.find( mid );
    if( mutation != mutations.end() ) {
        mutation->second.set_active( this, active );
    }
}

void player_morale::on_mutation_gain( const trait_id &mid )
{
    set_mutation( mid, true );
}

void player_morale::on_mutation_loss( const trait_id &mid )
{
    set_mutation( mid, false );
}

void player_morale::on_stat_change( const std::string &stat, int value )
{
    if( stat == "perceived_pain" ) {
        perceived_pain = value;
        update_masochist_bonus();
    }
    if( stat == "radiation" ) {
        radiation = value;
        update_radiophile_bonus();
    }
}

void player_morale::on_item_wear( const Character &guy, const item &it )
{
    set_worn( &guy, it, true );
}

void player_morale::on_item_takeoff( const Character &guy, const item &it )
{
    set_worn( &guy, it, false );
}

void player_morale::on_worn_item_transform( const Character &guy, const item &old_it,
        const item &new_it )
{
    set_worn( &guy, old_it, false );
    set_worn( &guy, new_it, true );
}

void player_morale::on_worn_item_washed( const Character &guy, const item &it )
{
    const auto update_body_part = [&]( body_part_data & bp_data ) {
        bp_data.filthy -= 1;
    };

    const body_part_set covered( ccb::domains::items::get_covered_body_parts( it ) );

    if( covered.any() ) {
        for( const bodypart_id &bp : guy.get_all_body_parts() ) {
            if( covered.test( bp.id() ) ) {
                update_body_part( body_parts[bp] );
            }
        }
    } else {
        update_body_part( no_body_part );
    }

    update_squeamish_penalty();
}

void player_morale::on_effect_int_change( const efftype_id &eid, int intensity,
        const bodypart_id &bp )
{
    if( eid == effect_took_prozac && bp == bodypart_str_id::NULL_ID() ) {
        set_prozac( intensity != 0 );
    } else if( eid == effect_took_prozac_bad && bp == bodypart_str_id::NULL_ID() ) {
        set_prozac_bad( intensity != 0 );
    } else if( eid == effect_cold && bp != bodypart_str_id::NULL_ID() ) {
        body_parts[bp].cold = intensity;
    } else if( eid == effect_hot && bp != bodypart_str_id::NULL_ID() ) {
        body_parts[bp].hot = intensity;
    }
}

void player_morale::set_worn( const Character *const guy, const item &it, bool worn )
{
    const bool filthy_gear = it.has_flag( json_flag_FILTHY );
    const bool integrated = it.has_flag( json_flag_INTEGRATED );
    const int sign = worn ? 1 : -1;

    const auto update_body_part = [&]( body_part_data & bp_data ) {
        if( filthy_gear ) {
            bp_data.filthy += sign;
        }
        // If armor is integrated (Subdermal CBM, Skin armor mutation) don't count it as covering
        if( !integrated ) {
            bp_data.covered += sign;
        }
    };

    const body_part_set covered( ccb::domains::items::get_covered_body_parts( it ) );

    if( covered.any() ) {
        if( guy != nullptr ) {
            for( const bodypart_id &bp : guy->get_all_body_parts() ) {
                if( covered.test( bp.id() ) ) {
                    update_body_part( body_parts[bp] );
                }
            }
        }
    } else {
        update_body_part( no_body_part );
    }

    if( filthy_gear ) {
        update_squeamish_penalty();
    }
    update_constrained_penalty();
}

void player_morale::set_prozac( bool new_took_prozac )
{
    if( took_prozac != new_took_prozac ) {
        took_prozac = new_took_prozac;
        update_masochist_bonus();
        invalidate();
    }
}

void player_morale::set_prozac_bad( bool new_took_prozac_bad )
{
    if( took_prozac_bad != new_took_prozac_bad ) {
        took_prozac_bad = new_took_prozac_bad;
        invalidate();
    }
}

void player_morale::update_masochist_bonus()
{
    const bool amateur_masochist = has_mutation( trait_MASOCHIST );
    const bool advanced_masochist = has_mutation( trait_MASOCHIST_MED ) ||
                                    has_mutation( trait_CENOBITE );
    const bool any_masochist = amateur_masochist || advanced_masochist;

    int bonus = 0;

    if( any_masochist ) {
        bonus = perceived_pain;
        if( amateur_masochist ) {
            bonus = std::min( bonus, 20 );
        }
        if( took_prozac ) {
            bonus = bonus / 2;
        }
    }
    set_permanent( morale_perm_masochist, bonus );
}

void player_morale::update_radiophile_bonus()
{
    const bool is_radiophile = has_mutation( trait_RADIOPHILE );

    int bonus = 0;

    if( is_radiophile ) {
        bonus = radiation / 20;
    }
    set_permanent( morale_perm_radiophile, bonus );
}

void player_morale::update_bodytemp_penalty( const Character *const guy,
        const time_duration &ticks )
{
    float max_cold_penalty = 0.0f;
    float max_hot_penalty = 0.0f;
    for( const std::pair<const bodypart_id, body_part_data> &bpt : body_parts ) {
        const bodypart_id bp = bpt.first;
        max_cold_penalty += body_parts[bp].cold * bp->cold_morale_mod;
        max_hot_penalty += body_parts[bp].hot * bp->hot_morale_mod;
    }
    if( max_cold_penalty != 0.0f ) {
        add( morale_cold, -2 * to_turns<int>( ticks ), -std::abs( max_cold_penalty ), 1_minutes, 30_seconds,
             true );
    }
    if( max_hot_penalty != 0 && !has_flag( guy, json_flag_HEAT_IMMUNE ) ) {
        add( morale_hot, -2 * to_turns<int>( ticks ), -std::abs( max_hot_penalty ), 1_minutes, 30_seconds,
             true );
    }
}

void player_morale::update_constrained_penalty()
{
    const auto bp_pen = [ this ]( bodypart_id bp, int pen ) -> int {
        return ( body_parts[bp].covered > 0 ) ? pen : 0;
    };
    int pen = 0;

    if( has_mutation( trait_VANITY ) ) {
        pen += bp_pen( bodypart_id( "mouth" ), 5 );
        pen += bp_pen( bodypart_id( "eyes" ), 5 );
    }
    if( has_mutation( trait_FLOWERS ) ) {
        pen += bp_pen( bodypart_id( "head" ), 10 );
    }
    if( has_mutation( trait_ROOTS1 ) || has_mutation( trait_ROOTS2 ) ||
        has_mutation( trait_ROOTS3 ) || has_mutation( trait_CHLOROMORPH ) ) {
        pen += bp_pen( bodypart_id( "foot_l" ), 5 );
        pen += bp_pen( bodypart_id( "foot_r" ), 5 );
    }
    if( has_mutation( trait_LEAVES2 ) || has_mutation( trait_LEAVES3 ) ) {
        pen += bp_pen( bodypart_id( "arm_l" ), 5 );
        pen += bp_pen( bodypart_id( "arm_r" ), 5 );
    }
    set_permanent( morale_perm_constrained, -std::min( pen, 10 ) );
}

void player_morale::update_squeamish_penalty()
{
    int penalty = 0;
    for( const std::pair<const bodypart_id, body_part_data> &bpt : body_parts ) {
        if( bpt.second.filthy > 0 ) {
            penalty += bpt.first->squeamish_penalty;
        }
    }
    penalty += 2 * std::min( static_cast<int>( no_body_part.filthy ), 3 );
    set_permanent( morale_perm_filthy, -penalty );
}
