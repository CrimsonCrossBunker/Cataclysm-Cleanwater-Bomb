#include <cmath>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character.h"
#include "domains/character/character_attire.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/character/effect.h"
#include "domains/items/item_pocket.h"
#include "domains/map/map_iterator.h"
#include "domains/systems/messages.h"
#include "domains/character/morale.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_pockets_ops.h"

struct itype;

static const efftype_id effect_took_prozac( "took_prozac" );
static const efftype_id effect_took_xanax( "took_xanax" );

static const itype_id itype_foodperson_mask( "foodperson_mask" );
static const itype_id itype_foodperson_mask_on( "foodperson_mask_on" );

static const morale_type morale_perm_fpmode_on( "morale_perm_fpmode_on" );
static const morale_type morale_perm_hoarder( "morale_perm_hoarder" );
static const morale_type morale_perm_noface( "morale_perm_noface" );
static const morale_type morale_perm_nomad( "morale_perm_nomad" );

static const trait_id trait_CENOBITE( "CENOBITE" );
static const trait_id trait_HOARDER( "HOARDER" );
static const trait_id trait_NOMAD( "NOMAD" );
static const trait_id trait_NOMAD2( "NOMAD2" );
static const trait_id trait_NOMAD3( "NOMAD3" );
static const trait_id trait_PROF_FOODP( "PROF_FOODP" );
static const trait_id trait_THRESH_SPECIES_RAVENFOLK( "THRESH_SPECIES_RAVENFOLK" );

void ccb::domains::character::update_morale( Character &char_self )
{
    char_self.mind().morale->decay( char_self, 1_minutes );
    ccb::domains::character::apply_persistent_morale( char_self );
}

void ccb::domains::character::hoarder_morale_penalty( Character &char_self )
{
    units::volume no_penalty_volume = 8000_ml;
    units::volume total_volume = 0_ml;

    std::vector<item_pocket *> top_pockets = ccb::domains::items::get_container_pockets(
                char_self.inventory_state().weapon );
    for( item &it : char_self.inventory_state().worn.worn_items() ) {
        std::vector<item_pocket *> worn_pockets = ccb::domains::items::get_container_pockets( it );
        top_pockets.insert( top_pockets.end(), worn_pockets.begin(), worn_pockets.end() );
    }
    for( const item_pocket *pocket : top_pockets ) {
        // Ablative stuff isn't gear, it is armor
        if( pocket->is_ablative() ) {
            continue;
        }
        total_volume += pocket->contents_volume();
    }
    int pen = ( no_penalty_volume - total_volume ) / 100_ml;
    if( pen >= 80 ) {
        pen = 60;
    } else if( pen <= 0 ) {
        pen = 0;
    } else if( pen <= 40 ) {
        // first 4L counts 10 per, next 4L is only 5 per
        pen = pen / 2 ;
    } else {
        pen = pen - 20 ;
    }

    if( char_self.has_effect( effect_took_xanax ) ) {
        pen = pen / 7;
    } else if( char_self.has_trait( trait_THRESH_SPECIES_RAVENFOLK ) ) {
        pen = pen / 4;
    } else if( char_self.has_effect( effect_took_prozac ) ) {
        pen = pen / 2;
    }
    if( pen > 0 ) {
        char_self.add_morale( morale_perm_hoarder, -pen, -pen, 1_minutes, 1_minutes, true );
    }
}

void ccb::domains::character::apply_persistent_morale( Character &char_self )
{
    // Hoarders get a morale penalty if they're not carrying a full inventory.
    if( char_self.has_trait( trait_HOARDER ) ) {
        ccb::domains::character::hoarder_morale_penalty( char_self );
    }
    // Nomads get a morale penalty if they stay near the same overmap tiles too long.
    if( char_self.has_trait( trait_NOMAD ) || char_self.has_trait( trait_NOMAD2 ) ||
        char_self.has_trait( trait_NOMAD3 ) ) {
        const tripoint_abs_omt ompos = char_self.pos_abs_omt();
        float total_time = 0.0f;
        // Check how long we've stayed in any overmap tile within 5 of us.
        const int max_dist = 5;
        for( const tripoint_abs_omt &pos : points_in_radius( ompos, max_dist ) ) {
            const float dist = rl_dist( ompos, pos );
            if( dist > max_dist ) {
                continue;
            }
            const auto iter = char_self.progression().overmap_time.find( pos.xy() );
            if( iter == char_self.progression().overmap_time.end() ) {
                continue;
            }
            // Count time in own tile fully, tiles one away as 4/5, tiles two away as 3/5, etc.
            total_time += to_moves<float>( iter->second ) * ( max_dist - dist ) / max_dist;
        }
        // Characters with higher tiers of Nomad suffer worse morale penalties, faster.
        int max_unhappiness;
        float min_time;
        float max_time;
        if( char_self.has_trait( trait_NOMAD ) ) {
            max_unhappiness = 20;
            min_time = to_moves<float>( 12_hours );
            max_time = to_moves<float>( 1_days );
        } else if( char_self.has_trait( trait_NOMAD2 ) ) {
            max_unhappiness = 40;
            min_time = to_moves<float>( 4_hours );
            max_time = to_moves<float>( 8_hours );
        } else { // traid_NOMAD3
            max_unhappiness = 60;
            min_time = to_moves<float>( 1_hours );
            max_time = to_moves<float>( 2_hours );
        }
        // The penalty starts at 1 at min_time and scales up to max_unhappiness at max_time.
        const float t = ( total_time - min_time ) / ( max_time - min_time );
        const int pen = std::ceil( lerp_clamped( 0, max_unhappiness, t ) );
        if( pen > 0 ) {
            char_self.add_morale( morale_perm_nomad, -pen, -pen, 1_minutes, 1_minutes, true );
        }
    }

    if( char_self.has_trait( trait_PROF_FOODP ) ) {
        // Losing your face is distressing
        if( !( char_self.is_wearing( itype_foodperson_mask ) ||
               char_self.is_wearing( itype_foodperson_mask_on ) ) ) {
            char_self.add_morale( morale_perm_noface, -20, -20, 1_minutes, 1_minutes, true );
        } else if( char_self.is_wearing( itype_foodperson_mask ) ||
                   char_self.is_wearing( itype_foodperson_mask_on ) ) {
            ccb::domains::character::rem_morale( char_self,  morale_perm_noface );
        }

        if( char_self.is_wearing( itype_foodperson_mask_on ) ) {
            char_self.add_morale( morale_perm_fpmode_on, 10, 10, 1_minutes, 1_minutes, true );
        } else {
            ccb::domains::character::rem_morale( char_self,  morale_perm_fpmode_on );
        }
    }
}

int Character::get_morale_level() const
{
    return mind_.morale->get_level();
}

void Character::add_morale( const morale_type &type, int bonus, int max_bonus,
                            const time_duration &duration, const time_duration &decay_start,
                            bool capped, const itype *item_type )
{
    mind_.morale->add( type, bonus, max_bonus, duration, decay_start, capped, item_type );
}

int Character::has_morale( const morale_type &type ) const
{
    return mind_.morale->has( type );
}

void ccb::domains::character::rem_morale( Character &char_self,  const morale_type &type,
        const itype *item_type )
{
    char_self.mind().morale->remove( type, item_type );
}

void Character::clear_morale()
{
    mind_.morale->clear();
}

bool ccb::domains::character::has_morale_to_read( const Character &char_self )
{
    return char_self.get_morale_level() >= -40;
}

void outfit::check_and_recover_morale( player_morale &test_morale, const Character &guy ) const
{
    for( const item &wit : worn ) {
        test_morale.on_item_wear( guy, wit );
    }
}

void ccb::domains::character::check_and_recover_morale( Character &char_self )
{
    player_morale test_morale;

    char_self.inventory_state().worn.check_and_recover_morale( test_morale, char_self );

    for( const trait_id &mut : ccb::domains::character::get_functioning_mutations( char_self ) ) {
        test_morale.on_mutation_gain( mut );
    }

    for( auto &elem : char_self.get_effects_map() ) {
        for( const std::pair<const bodypart_id, effect> &_effect_it : elem.second ) {
            const effect &e = _effect_it.second;
            test_morale.on_effect_int_change( e.get_id(), e.get_intensity(), e.get_bp() );
        }
    }

    test_morale.on_stat_change( "hunger", char_self.get_hunger() );
    test_morale.on_stat_change( "thirst", char_self.get_thirst() );
    test_morale.on_stat_change( "sleepiness", char_self.get_sleepiness() );
    test_morale.on_stat_change( "pain", char_self.get_pain() );
    test_morale.on_stat_change( "pkill", char_self.get_painkiller() );
    test_morale.on_stat_change( "perceived_pain", char_self.get_perceived_pain() );
    test_morale.on_stat_change( "radiation", char_self.get_rad() );

    ccb::domains::character::apply_persistent_morale( char_self );

    if( !char_self.mind().morale->consistent_with( test_morale ) ) {

        add_msg_debug( debugmode::DF_CHARACTER, "Test morale:\n%s\n", test_morale.to_string_writable() );
        add_msg_debug( debugmode::DF_CHARACTER, "Actual %s morale:\n%s\n", char_self.disp_name( true ),
                       char_self.mind().morale->to_string_writable() );

        char_self.mind().morale->sync_permanent( test_morale ); // Recover only permanent morale
        add_msg_debug( debugmode::DF_CHARACTER, "%s morale was recovered.", char_self.disp_name( true ) );
    }
}

void ccb::domains::character::calc_morale_focus_breakdown(
    Character &char_self, int &out_equilibrium, int &out_pain_penalty, int &out_sleepiness_penalty )
{
    int equilibrium = ccb::domains::character::calc_focus_equilibrium( char_self );

    int sleepiness_penalty = 0;
    const int sleepiness_cap = ccb::domains::character::focus_equilibrium_sleepiness_cap( char_self,
                               equilibrium );

    if( sleepiness_cap < equilibrium ) {
        sleepiness_penalty = equilibrium - sleepiness_cap;
        equilibrium = sleepiness_cap;
    }

    int pain_penalty = 0;
    if( char_self.get_perceived_pain() && !char_self.has_trait( trait_CENOBITE ) ) {
        pain_penalty = ccb::domains::character::calc_focus_equilibrium( char_self,
                       true ) - equilibrium - sleepiness_penalty;
    }

    out_equilibrium = equilibrium;
    out_pain_penalty = pain_penalty;
    out_sleepiness_penalty = sleepiness_penalty;
}
