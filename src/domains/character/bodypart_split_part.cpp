#include "domains/character/bodypart.h"
#include "domains/combat/damage.h"
#include "domains/systems/enums.h"
#include "domains/systems/flat_set.h"
#include "domains/systems/translation.h"
#include "domains/systems/units.h"
#include "domains/systems/weighted_list.h"
#include <algorithm>
#include <memory>
#include <set>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>
#include "domains/character/body_part_set.h"
#include "domains/systems/calendar.h"
#include "domains/creatures/creature.h"
#include "domains/systems/debug.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "domains/systems/json.h"
#include "domains/systems/localized_comparator.h"
#include "sim/scripting/domain_content_registries.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/systems/messages.h"
#include "domains/character/pimpl.h"
#include "domains/systems/rng.h"
#include "domains/character/subbodypart.h"
#include "domains/systems/type_id.h"
#include "domains/character/wound.h"

bodypart_id bodypart::get_id() const
{
    return id;
}

void bodypart::set_hp_to_max()
{
    hp_cur = hp_max;
}

bool bodypart::is_at_max_hp() const
{
    return hp_cur == hp_max;
}

float bodypart::get_wetness_percentage() const
{
    if( id->drench_max == 0 ) {
        return 0.0f;
    } else {
        return static_cast<float>( wetness ) / id->drench_max;
    }
}

bool bodypart::compare_encumbrance_data( const bodypart &bp ) const
{
    return encumb_data == bp.encumb_data;
}

int bodypart::get_layer_penalty() const
{
    return encumb_data.layer_penalty;
}

int bodypart::get_final_encumbrance( const Creature &mon ) const
{
    return std::max( 0.0, mon.enchantment_cache->modify_encumbrance( id, encumb_data.encumbrance ) );
}

int bodypart::get_encumbrance_threshold() const
{
    return id->encumbrance_threshold;
}

bool bodypart::is_limb_overencumbered( const Creature &mon ) const
{
    return get_final_encumbrance( mon ) >= id->encumbrance_limit;
}

bool bodypart::has_conditional_flag( const Creature &mon, const json_character_flag &flag ) const
{
    return id->conditional_flags.count( flag ) > 0 && hp_cur > id->health_limit &&
           !is_limb_overencumbered( mon );
}

std::set<matec_id> bodypart::get_limb_techs( const Creature &mon ) const
{
    std::set<matec_id> result;
    if( !ccb::sim::random::ratio( mon.world(),  get_final_encumbrance( mon ),
                                  id->technique_enc_limit ) &&
        hp_cur > id->health_limit ) {
        result.insert( id->techniques.begin(), id->techniques.end() );
    }
    return result;
}

std::vector<bp_onhit_effect> bodypart::get_onhit_effects( damage_type_id dtype ) const
{
    std::vector<bp_onhit_effect> result;
    for( const bp_onhit_effect &effect : id->effects_on_hit ) {
        if( effect.dtype == dtype || effect.dtype == damage_type_id::NULL_ID() ) {
            result.push_back( effect );
        }
    }
    return result;
}

float bodypart::wound_adjusted_limb_value( const float val, const limb_score_id &score ) const
{
    double percent = static_cast<double>( get_hp_cur() ) /
                     static_cast<double>( get_hp_max() );

    float wound_score_penalty = 0.f;

    if( id->has_limb_score( score ) ) {
        for( const wound &wd : wounds ) {
            for( const wound_limb_score &s : wd.type->get_limb_scores() ) {
                if( s.score == score ) {
                    wound_score_penalty += s.value;
                }
            }
        }
    }

    if( percent > 0.75 ) {
        return val * ( 1 - wound_score_penalty );
    }
    percent /= 0.75;
    return val * ( static_cast<float>( percent ) - wound_score_penalty );
}

float bodypart::encumb_adjusted_limb_value( const Creature &mon, const float val ) const
{
    int enc = get_final_encumbrance( mon );
    // Check if we're over our encumbrance limit, return 0 if so
    if( is_limb_overencumbered( mon ) ) {
        return 0;
    }
    // Reduce encumbrance by the limb's encumbrance threshold, limiting to 0
    enc = std::max( 0, ( enc - get_encumbrance_threshold() ) );
    // This is designed to get a 5% adjustment for an increase of 3 encumbrance, with further
    // adjustments decreasing to avoid a multiplier of 0 (or infinity if reciprocal).
    return val * 19.0f / ( 19.0f + enc / 3.0f );
}

float bodypart::skill_adjusted_limb_value( float val, int skill ) const
{
    const float mitigated_score = val * ( 1.0f + ( skill / 10.0f ) );
    return std::min( val, mitigated_score );
}

float bodypart::get_limb_score( const Creature &mon, const limb_score_id &score, int skill,
                                int override_encumb,
                                int override_wounds ) const
{
    bool process_wounds = override_wounds == 1 || ( override_wounds == -1 &&
                          score->affected_by_wounds() );
    bool process_encumb = override_encumb == 1 || ( override_encumb == -1 &&
                          score->affected_by_encumb() );

    float sc = id->get_limb_score( score );
    if( process_wounds ) {
        sc = wound_adjusted_limb_value( sc, score );
    }
    if( process_encumb ) {
        sc = encumb_adjusted_limb_value( mon, sc );
    }
    if( skill >= 0 ) {
        sc = skill_adjusted_limb_value( sc, skill );
    }
    return sc;
}

float bodypart::get_limb_score_max( const limb_score_id &score ) const
{
    return id->get_limb_score_max( score );
}

const std::vector<wound> &bodypart::get_wounds() const
{
    return wounds;
}

std::vector<wound> &bodypart::get_wounds()
{
    return wounds;
}

void bodypart::add_or_worsen_wound( const wound_type_id wd,
                                    const ccb::sim::WorldRuntime *world )
{
    wound wo = wound( wd, world );
    add_or_worsen_wound( wo, world );
}

void bodypart::add_or_worsen_wound( const wound &wd,
                                    const ccb::sim::WorldRuntime *world )
{
    const std::vector<wound_progress> &wound_progression = wd.type->wound_progression;

    // todo: move one_in( 2 ) to something more reasonable
    // maybe checking hit_size of a limb against some new wound size property?
    if( has_wound( wd.type ) && !wound_progression.empty() && ccb::sim::random::chance( world,  2 ) ) {
        for( const wound_progress &wdp : wound_progression ) {
            if( ccb::sim::random::ratio( world,  wdp.chance, 100 ) ) {

                const wound *old_wound = get_wound( wd.type );
                wound new_wound = wound( wdp.id, world );
                new_wound += *old_wound;

                add_msg_debug( debugmode::DF_WOUNDS,
                               "at bodypart %s, wound %s (pain %d, duration %s) progresses to wound %s (pain %d, duration %s).",
                               id.str(),
                               wd.type.str(),
                               wd.get_pain(),
                               to_string_writable( wd.get_healing_time() ),
                               new_wound.type.str(),
                               new_wound.get_pain(),
                               to_string_writable( new_wound.get_healing_time() )
                             );

                remove_wound( *old_wound );
                add_wound( new_wound );
                return;
            }
        }

    } else {

        add_msg_debug( debugmode::DF_WOUNDS,
                       "at bodypart %s, adding wound %s (pain %d, duration %s).",
                       id.str(),
                       wd.type.str(),
                       wd.get_pain(),
                       to_string_writable( wd.get_healing_time() )
                     );

        add_wound( wd );
    }
}

void bodypart::add_wound( const wound &wd )
{
    wounds.emplace_back( wd );
}

void bodypart::add_wound( const wound_type_id wd )
{
    wounds.emplace_back( wd );
}

bool bodypart::has_wounds() const
{
    return !wounds.empty();
}

bool bodypart::has_wound( const wound_type_id wd ) const
{
    for( const wound &wound : wounds ) {
        if( wound.type == wd ) {
            return true;
        }
    }
    return false;
}

wound *bodypart::get_wound( const wound_type_id wd_id )
{
    // picks the first one; maybe not desired?
    auto it = std::find_if( wounds.begin(), wounds.end(), [wd_id]( wound wd ) {
        return wd.type == wd_id;
    } );

    if( it == wounds.end() ) {
        debugmsg( "Tried to get wound %s from bodypart %s, but none were found", wd_id.str(), id.str() );
        return nullptr;
    }
    return &*it;
}

void bodypart::remove_wound( const wound wd )
{
    const auto it = std::find( wounds.begin(), wounds.end(), wd );
    if( it != wounds.end() ) {
        wounds.erase( it );
    }
}

void bodypart::remove_wound( const wound_type_id wd )
{
    const auto it = std::find_if( wounds.begin(), wounds.end(), [wd]( const wound & existing_wound ) {
        return existing_wound.type == wd;
    } );
    if( it != wounds.end() ) {
        wounds.erase( it );
    }
}

void bodypart::remove_all_wounds_of_type( const wound_type_id wd )
{
    wounds.erase( std::remove_if( wounds.begin(), wounds.end(), [wd]( const wound & existing_wound ) {
        return existing_wound.type == wd;
    } ), wounds.end() );
}

void bodypart::update_wounds( time_duration time_passed )
{
    wounds.erase( std::remove_if( wounds.begin(), wounds.end(), [time_passed]( wound & wd ) {
        return wd.update_wound( time_passed );
    } ), wounds.end() );
}

int bodypart::get_hp_cur() const
{
    return hp_cur;
}

int bodypart::get_hp_max() const
{
    return hp_max;
}

int bodypart::get_healed_total() const
{
    return healed_total;
}

int bodypart::get_damage_bandaged() const
{
    return damage_bandaged;
}

int bodypart::get_damage_disinfected() const
{
    return damage_disinfected;
}

int bodypart::get_drench_capacity() const
{
    return id->drench_max;
}

int bodypart::get_wetness() const
{
    return wetness;
}

int bodypart::get_frostbite_timer() const
{
    return frostbite_timer;
}

units::temperature bodypart::get_temp_cur() const
{
    return temp_cur;
}

units::temperature bodypart::get_temp_conv() const
{
    return temp_conv;
}

int bodypart::get_bmi_encumbrance_threshold() const
{
    return id->bmi_encumbrance_threshold;
}

float bodypart::get_bmi_encumbrance_scalar() const
{
    return id->bmi_encumbrance_scalar;
}

std::array<int, NUM_WATER_TOLERANCE> bodypart::get_mut_drench() const
{
    return mut_drench;
}

float bodypart::get_hit_size() const
{
    return id->hit_size;
}

int bodypart::get_power_efficiency() const
{
    return id->power_efficiency;
}

void bodypart::set_hp_cur( int set )
{
    hp_cur = set;
}

void bodypart::set_hp_max( int set )
{
    hp_max = set;
}

void bodypart::set_healed_total( int set )
{
    healed_total = set;
}

void bodypart::set_damage_bandaged( int set )
{
    damage_bandaged = set;
}

void bodypart::set_damage_disinfected( int set )
{
    damage_disinfected = set;
}

void bodypart::set_encumbrance_data( const encumbrance_data &set )
{
    encumb_data = set;
}

void bodypart::set_mut_drench( const std::pair<water_tolerance, int> &set )
{
    if( set.first < WT_IGNORED || set.first > NUM_WATER_TOLERANCE ) {
        debugmsg( "Tried to use invalid water tolerance enum in set_mut_drench()." );
    }
    mut_drench[set.first] = set.second;
}

void bodypart::set_wetness( int set )
{
    wetness = set;
}

void bodypart::set_temp_cur( units::temperature set )
{
    temp_cur = set;
}

void bodypart::set_temp_conv( units::temperature set )
{
    temp_conv = set;
}

void bodypart::set_frostbite_timer( int set )
{
    frostbite_timer = set;
}

void bodypart::mod_hp_cur( int mod )
{
    hp_cur += mod;
}

void bodypart::mod_hp_max( int mod )
{
    hp_max += mod;
}

void bodypart::mod_healed_total( int mod )
{
    healed_total += mod;
}

void bodypart::mod_damage_bandaged( int mod )
{
    damage_bandaged += mod;
}

void bodypart::mod_damage_disinfected( int mod )
{
    damage_disinfected += mod;
}

void bodypart::mod_wetness( int mod )
{
    wetness += mod;
}

void bodypart::mod_temp_cur( units::temperature_delta mod )
{
    temp_cur += mod;
}

void bodypart::mod_temp_conv( units::temperature_delta mod )
{
    temp_conv += mod;
}

void bodypart::mod_frostbite_timer( int mod )
{
    frostbite_timer += mod;
}

void bodypart::serialize( JsonOut &json ) const
{
    json.start_object();
    json.member( "id", id );
    json.member( "hp_cur", hp_cur );
    json.member( "hp_max", hp_max );
    json.member( "healed_total", healed_total );
    json.member( "damage_bandaged", damage_bandaged );
    json.member( "damage_disinfected", damage_disinfected );

    json.member( "wetness", wetness );
    json.member( "temp_cur", units::to_legacy_bodypart_temp( temp_cur ) );
    json.member( "temp_conv", units::to_legacy_bodypart_temp( temp_conv ) );
    json.member( "frostbite_timer", frostbite_timer );

    json.member( "wounds", wounds );

    json.end_object();
}

void bodypart::deserialize( const JsonObject &jo )
{
    jo.read( "id", id, true );
    jo.read( "hp_cur", hp_cur, true );
    jo.read( "hp_max", hp_max, true );
    jo.read( "healed_total", healed_total );
    jo.read( "damage_bandaged", damage_bandaged, true );
    jo.read( "damage_disinfected", damage_disinfected, true );

    jo.read( "wetness", wetness, true );
    if( int legacy_temp_cur; jo.read( "temp_cur", legacy_temp_cur, true ) ) {
        temp_cur = units::from_legacy_bodypart_temp( legacy_temp_cur );
    }
    if( int legacy_temp_conv; jo.read( "temp_conv", legacy_temp_conv, true ) ) {
        temp_conv = units::from_legacy_bodypart_temp( legacy_temp_conv );
    }
    jo.read( "frostbite_timer", frostbite_timer, true );

    jo.read( "wounds", wounds );

}

void stat_hp_mods::load( const JsonObject &jsobj )
{
    optional( jsobj, was_loaded, "str_mod", str_mod, 3.0f );
    optional( jsobj, was_loaded, "dex_mod", dex_mod, 0.0f );
    optional( jsobj, was_loaded, "int_mod", int_mod, 0.0f );
    optional( jsobj, was_loaded, "per_mod", per_mod, 0.0f );

    optional( jsobj, was_loaded, "health_mod", health_mod, 0.0f );
}

void stat_hp_mods::deserialize( const JsonObject &jo )
{
    load( jo );
}
