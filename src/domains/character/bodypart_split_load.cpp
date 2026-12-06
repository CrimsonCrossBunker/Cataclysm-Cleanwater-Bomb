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

static body_part legacy_id_to_enum( const std::string &legacy_id )
{
    static const std::unordered_map<std::string, body_part> body_parts = {
        { "TORSO", bp_torso },
        { "HEAD", bp_head },
        { "EYES", bp_eyes },
        { "MOUTH", bp_mouth },
        { "ARM_L", bp_arm_l },
        { "ARM_R", bp_arm_r },
        { "HAND_L", bp_hand_l },
        { "HAND_R", bp_hand_r },
        { "LEG_L", bp_leg_l },
        { "LEG_R", bp_leg_r },
        { "FOOT_L", bp_foot_l },
        { "FOOT_R", bp_foot_r },
        { "NUM_BP", num_bp },
    };
    const auto &iter = body_parts.find( legacy_id );
    if( iter == body_parts.end() ) {
        debugmsg( "Invalid body part legacy id %s", legacy_id.c_str() );
        return num_bp;
    }

    return iter->second;
}

namespace
{
class encumbrance_per_weight_reader : public generic_typed_reader<encumbrance_per_weight_reader>
{
    public:
        std::pair<units::mass, int> get_next( const JsonValue &jv ) const {
            std::pair<units::mass, int> ret;
            if( !jv.test_object() ) {
                jv.throw_error( "Invalid format" );
            }
            JsonObject entry = jv.get_object();
            entry.read( "weight", ret.first, true );
            entry.read( "encumbrance", ret.second, true );
            return ret;
        }
};

// similar to weighted_string_id_reader, but different enough to not really work
struct limb_type_reader : generic_typed_reader<limb_type_reader> {
    bp_type &primary; // there's a separate variable tracking the "primary" limb type
    mutable std::pair<bp_type, float> max = { bp_type::num_types, 0.f }; // track max to set primary
    float default_weight;

    limb_type_reader( bp_type &primary_, const float def ) : primary( primary_ ),
        default_weight( def ) {}

    std::pair<bp_type, float> get_next( const JsonValue &jv ) const {
        std::pair<bp_type, float> ret{ bp_type::num_types, default_weight };
        if( jv.test_array() ) { // [ [ "head", 0.5 ], [ "arm", 0.3 ] ]
            JsonArray ja = jv.get_array();
            ja.read( 0, ret.first );
            ja.read( 1, ret.second );
        } else if( jv.test_string() ) { // "head" or [ "head", "arm" ]
            jv.read( ret.first );
        } else {
            jv.throw_error( "Invalid format for limb type" );
        }
        // update primary to the highest weight
        if( max.first == bp_type::num_types || max.second < ret.second ) {
            max = ret;
            primary = ret.first;
        }
        return ret;
    }
};
} // namespace

static void load_bodypart_text_and_vitals( body_part_type &bp, const JsonObject &jo,
        const bool was_loaded )
{
    mandatory( jo, was_loaded, "id", bp.id );

    mandatory( jo, was_loaded, "name", bp.name );
    // This is NOT the plural of `name`; it's a name referring to the pair of
    // bodyparts which this bodypart belongs to, and thus should not be implemented
    // using "n_gettext" or "translation::make_plural". Otherwise, in languages
    // without plural forms, translation of this string would indicate it
    // to be a left or right part, while it is not.
    optional( jo, was_loaded, "name_multiple", bp.name_multiple );

    mandatory( jo, was_loaded, "accusative", bp.accusative );
    // same as the above comment
    optional( jo, was_loaded, "accusative_multiple", bp.accusative_multiple );

    mandatory( jo, was_loaded, "heading", bp.name_as_heading );
    // Same as the above comment
    mandatory( jo, was_loaded, "heading_multiple", bp.name_as_heading_multiple );
    optional( jo, was_loaded, "hp_bar_ui_text", bp.hp_bar_ui_text );
    mandatory( jo, was_loaded, "encumbrance_text", bp.encumb_text );
    mandatory( jo, was_loaded, "hit_size", bp.hit_size );
    mandatory( jo, was_loaded, "hit_difficulty", bp.hit_difficulty );

    mandatory( jo, was_loaded, "base_hp", bp.base_hp );
    optional( jo, was_loaded, "stat_hp_mods", bp.hp_mods );
    optional( jo, was_loaded, "heal_bonus", bp.heal_bonus, 0 );
    optional( jo, was_loaded, "mend_rate", bp.mend_rate, 1.0f );

    mandatory( jo, was_loaded, "drench_capacity", bp.drench_max );
    optional( jo, was_loaded, "drench_increment", bp.drench_increment, 2 );
    optional( jo, was_loaded, "drying_rate", bp.drying_rate, 1.0f );

    optional( jo, was_loaded, "wet_morale", bp.wet_morale, 0 );

    optional( jo, was_loaded, "ugliness", bp.ugliness, 0 );
    optional( jo, was_loaded, "ugliness_mandatory", bp.ugliness_mandatory, 0 );

    optional( jo, was_loaded, "is_limb", bp.is_limb, false );
    optional( jo, was_loaded, "is_vital", bp.is_vital, false );
}

static void load_bodypart_connections( body_part_type &bp, const JsonObject &jo,
        const bool was_loaded, bp_type &primary_limb_type )
{
    mandatory( jo, was_loaded, "limb_types", bp.limbtypes,
               limb_type_reader{ primary_limb_type, 1.0f } );

    // tokens are actually legacy code that should be on their way out.
    if( !was_loaded ) {
        optional( jo, was_loaded, "legacy_id", bp.legacy_id, "BP_NULL" );
        bp.set_legacy_body_part( bp.legacy_id );
    } else {
        // Derived body parts do not own the base part's legacy slot.
        bp.set_legacy_body_part( "BP_NULL" );
    }

    optional( jo, was_loaded, "env_protection", bp.env_protection, 0 );

    int legacy_fire_warmth_bonus = units::to_legacy_bodypart_temp_delta( bp.fire_warmth_bonus );
    optional( jo, was_loaded, "fire_warmth_bonus", legacy_fire_warmth_bonus, 0 );
    bp.fire_warmth_bonus = units::from_legacy_bodypart_temp_delta( legacy_fire_warmth_bonus );

    mandatory( jo, was_loaded, "main_part", bp.main_part );
    if( bp.main_part == bp.id ) {
        mandatory( jo, was_loaded, "connected_to", bp.connected_to );
    } else {
        bp.connected_to = bp.main_part;
    }

    // turn off blindly copying-from to prevent accidental inconsistent opposites
    if( jo.has_string( "opposite_part" ) ) {
        mandatory( jo, was_loaded, "opposite_part", bp.opposite_part );
    } else {
        bp.opposite_part = bp.id;
    }
}

static void load_bodypart_behavior_and_limits( body_part_type &bp, const JsonObject &jo,
        const bool was_loaded, int &bionic_slots )
{
    optional( jo, was_loaded, "windage_effect", bp.windage_effect, efftype_id::NULL_ID() );
    optional( jo, was_loaded, "no_power_effect", bp.no_power_effect, efftype_id::NULL_ID() );
    optional( jo, was_loaded, "smash_message", bp.smash_message );
    optional( jo, was_loaded, "smash_efficiency", bp.smash_efficiency, 0.5f );
    optional( jo, was_loaded, "pain_mod", bp.pain_mod, 1.f );

    optional( jo, was_loaded, "hot_morale_mod", bp.hot_morale_mod, 0.0 );
    optional( jo, was_loaded, "cold_morale_mod", bp.cold_morale_mod, 0.0 );

    optional( jo, was_loaded, "feels_discomfort", bp.feels_discomfort, true );

    optional( jo, was_loaded, "squeamish_penalty", bp.squeamish_penalty, 0 );

    optional( jo, was_loaded, "bionic_slots", bionic_slots, 0 );

    optional( jo, was_loaded, "flags", bp.flags );
    optional( jo, was_loaded, "conditional_flags", bp.conditional_flags );

    optional( jo, was_loaded, "encumbrance_threshold", bp.encumbrance_threshold, 0 );
    optional( jo, was_loaded, "encumbrance_limit", bp.encumbrance_limit, 100 );
    optional( jo, was_loaded, "health_limit", bp.health_limit, 1 );
    optional( jo, was_loaded, "techniques", bp.techniques );
    optional( jo, was_loaded, "technique_encumbrance_limit", bp.technique_enc_limit, 50 );
    optional( jo, was_loaded, "bmi_encumbrance_threshold", bp.bmi_encumbrance_threshold, 999 );
    optional( jo, was_loaded, "bmi_encumbrance_scalar", bp.bmi_encumbrance_scalar, 0 );

    optional( jo, was_loaded, "power_efficiency", bp.power_efficiency, 0 );

    optional( jo, was_loaded, "similar_bodypart", bp.similar_bodypart );
}

static void load_bodypart_scores_and_combat( body_part_type &bp, const JsonObject &jo,
        const bool was_loaded, std::map<limb_score_id, bp_limb_score> &limb_scores,
        damage_instance &damage, resistances &armor )
{
    if( jo.has_member( "limb_scores" ) ) {
        limb_scores.clear();
        const JsonArray &jarr = jo.get_array( "limb_scores" );
        for( const JsonValue jval : jarr ) {
            bp_limb_score bpls;
            const limb_score_id score_id = limb_score_id( jval.get_array().get_string( 0 ) );
            bpls.score = jval.get_array().get_float( 1 );
            bpls.max = jval.get_array().size() > 2 ? jval.get_array().get_float( 2 ) : bpls.score;
            limb_scores[score_id] = bpls;
        }
    }

    if( jo.has_array( "effects_on_hit" ) ) {
        bp.effects_on_hit.clear();
        for( const JsonObject effect_jo : jo.get_array( "effects_on_hit" ) ) {
            bp_onhit_effect eff;
            eff.load( effect_jo );
            bp.effects_on_hit.push_back( eff );
        }
    }

    if( jo.has_array( "qualities" ) ) {
        bp.qualities.clear();
        for( const JsonObject qual_jo : jo.get_array( "qualities" ) ) {
            bp_qualities_provided qual;
            qual.load( qual_jo );
            bp.qualities.push_back( qual );
        }
    }

    if( jo.has_array( "temp_mod" ) ) {
        JsonArray temp_array = jo.get_array( "temp_mod" );
        bp.temp_min = units::from_legacy_bodypart_temp_delta( temp_array.get_int( 0 ) );
        bp.temp_max = units::from_legacy_bodypart_temp_delta( temp_array.get_int( 1 ) );
    }

    optional( jo, was_loaded, "unarmed_damage", damage );

    if( jo.has_object( "armor" ) ) {
        armor = resistances();
        armor = load_resistances_instance( jo.get_object( "armor" ) );
    }
}

void body_part_type::load( const JsonObject &jo, std::string_view )
{
    load_bodypart_text_and_vitals( *this, jo, was_loaded );
    load_bodypart_connections( *this, jo, was_loaded, _primary_limb_type );
    load_bodypart_behavior_and_limits( *this, jo, was_loaded, bionic_slots_ );
    load_bodypart_scores_and_combat( *this, jo, was_loaded, limb_scores, damage, armor );

    mandatory( jo, was_loaded, "side", part_side );

    mandatory( jo, was_loaded, "sub_parts", sub_parts );

    optional( jo, was_loaded, "encumbrance_per_weight", encumbrance_per_weight,
              encumbrance_per_weight_reader{} );
}

void body_part_type::set_legacy_body_part( const std::string &legacy_slot )
{
    legacy_id = legacy_slot;
    token = legacy_id == "BP_NULL" ? num_bp : legacy_id_to_enum( legacy_id );
}

void bp_onhit_effect::load( const JsonObject &jo )
{
    mandatory( jo, false, "id", id );
    optional( jo, false, "global", global );
    optional( jo, false, "dmg_type", dtype, damage_type_id::NULL_ID() );
    optional( jo, false, "dmg_threshold", dmg_threshold, 1 );
    optional( jo, false, "dmg_scale_increment", scale_increment, 1.0f );
    optional( jo, false, "chance", chance, 100 );
    optional( jo, false, "chance_dmg_scaling", chance_dmg_scaling, 0.0f );
    optional( jo, false, "intensity", intensity, 1 );
    optional( jo, false, "intensity_dmg_scaling", intensity_dmg_scaling, 0.0f );
    optional( jo, false, "max_intensity", max_intensity, INT_MAX );
    optional( jo, false, "duration", duration, 1 );
    optional( jo, false, "duration_dmg_scaling", duration_dmg_scaling, 0.0f );
    optional( jo, false, "max_duration", max_duration, INT_MAX );
}

void bp_qualities_provided::load( const JsonObject &jo )
{
    mandatory( jo, false, "quality", quality );
    mandatory( jo, false, "level", level );
    optional( jo, false, "disable_percent", disable_percent, numeric_bound_reader<float> {0.f, 1.f},
              0.f );
}

float body_part_type::get_limb_score( const limb_score_id &id ) const
{
    const auto it = limb_scores.find( id );
    return it == limb_scores.end() ? 0.0f : it->second.score;
}

float body_part_type::get_limb_score_max( const limb_score_id &id ) const
{
    const auto it = limb_scores.find( id );
    return it == limb_scores.end() ? 0.0f : it->second.max;
}

bool body_part_type::has_limb_score( const limb_score_id &id ) const
{
    return limb_scores.count( id );
}

damage_instance body_part_type::unarmed_damage_instance() const
{
    return damage;
}

float body_part_type::unarmed_damage( const damage_type_id &dt ) const
{
    return damage.type_damage( dt );
}

float body_part_type::total_unarmed_damage() const
{
    return damage.total_damage();
}

float body_part_type::unarmed_arpen( const damage_type_id &dt ) const
{
    return damage.type_arpen( dt );
}

float body_part_type::damage_resistance( const damage_type_id &dt ) const
{
    return armor.type_resist( dt );
}

float body_part_type::damage_resistance( const damage_unit &du ) const
{
    return armor.get_effective_resist( du );
}

std::set<translation, localized_comparator> body_part_type::consolidate(
    std::vector<sub_bodypart_id> &covered )
{
    std::set<translation, localized_comparator> to_return;
    std::vector<bodypart_id> full_bps;

    //first try to compress sets of sub body parts together into a full limb
    for( size_t i = 0; i < covered.size(); i++ ) {
        const sub_bodypart_id &sbp = covered[i];
        if( sbp == sub_bodypart_str_id::NULL_ID() ) {
            // if we have already covered this continue
            continue;
        }

        // try to find all matching sublimbs from the parent
        bool found_all = true;
        for( const sub_bodypart_str_id &searching : sbp->parent->sub_parts ) {
            //skip secondary locations for this
            if( !searching->secondary &&
                std::find( covered.begin(), covered.end(), searching.id() ) == covered.end() ) {
                found_all = false;
                break;
            }
        }

        // if found all consolidate all the limb bits together
        // TODO: shouldn't need so many loops to do this
        if( found_all ) {
            full_bps.emplace_back( sbp->parent );
            // set the initial to a skipped value
            for( const sub_bodypart_str_id &searching : sbp->parent->sub_parts ) {
                if( !searching->secondary ) {
                    auto sbp_it = std::find( covered.begin(), covered.end(), searching.id() );
                    *sbp_it = sub_bodypart_str_id::NULL_ID();
                }
            }
        }
    }

    // now try and compress together matching limbs
    for( size_t i = 0; i < full_bps.size(); i++ ) {
        const bodypart_id &bp = full_bps[i];

        if( bp == bodypart_str_id::NULL_ID().id() ) {
            //its already been covered
            continue;
        }
        // bodyparts with no opposite are their own opposite
        if( bp->opposite_part.id() == bp ) {
            // if no opposite don't look for one
            to_return.insert( bp->name_as_heading );
            continue;
        }
        auto bp_itt = std::find( full_bps.begin(), full_bps.end(), bp->opposite_part );
        if( bp_itt == full_bps.end() ) {
            // if we didn't find the match just add the limb we were just looking at
            to_return.insert( bp->name_as_heading );
            continue;
        }

        *bp_itt = bodypart_str_id::NULL_ID().id();
        to_return.insert( bp->name_as_heading_multiple );

    }

    for( size_t i = 0; i < covered.size(); i++ ) {
        const sub_bodypart_id &sbp = covered[i];
        if( sbp == sub_bodypart_str_id::NULL_ID() ) {
            // if we have already covered this value as a pair continue
            continue;
        }
        sub_bodypart_id temp;
        // if our sub part has an opposite
        if( sbp->opposite != sub_bodypart_str_id::NULL_ID() && sbp->opposite != sbp.id() ) {
            temp = sbp->opposite;
        } else {
            // if it doesn't have an opposite add it to the return vector alone and continue
            to_return.insert( sbp->name );
            continue;
        }

        bool found = false;
        for( sub_bodypart_id &sbp_it : covered ) {
            // go through each body part and test if its partner is there as well
            if( temp == sbp_it ) {
                // add the multiple name not the single
                to_return.insert( sbp->name_multiple );
                found = true;
                // set the found part to a null value
                sbp_it = sub_bodypart_str_id::NULL_ID();
                break;
            }
        }
        // if we didn't find its pair print it normally
        if( !found ) {
            to_return.insert( sbp->name );
        }
    }

    return to_return;
}

std::set<translation, localized_comparator> body_part_type::consolidate(
    std::vector<bodypart_id> &covered )
{
    std::set<translation, localized_comparator> to_return;

    // now try and compress together matching limbs
    for( size_t i = 0; i < covered.size(); i++ ) {
        const bodypart_id &bp = covered[i];

        if( bp == bodypart_str_id::NULL_ID().id() ) {
            //its already been covered
            continue;
        }
        // bodyparts with no opposite are their own opposite
        if( bp->opposite_part.id() == bp ) {
            // if no opposite don't look for one
            to_return.insert( bp->name_as_heading );
            continue;
        }
        auto bp_itt = std::find( covered.begin(), covered.end(), bp->opposite_part );
        if( bp_itt == covered.end() ) {
            // if we didn't find the match just add the limb we were just looking at
            to_return.insert( bp->name_as_heading );
            continue;
        }

        *bp_itt = bodypart_str_id::NULL_ID().id();
        to_return.insert( bp->name_as_heading_multiple );
    }

    return to_return;
}

bool encumbrance_data::add_sub_location(
    const layer_level level, const sub_bodypart_id sbp )
{
    for( const sub_bodypart_id &layer_sbp : layer_penalty_details[static_cast<size_t>
            ( level )].covered_sub_parts ) {
        // if we find a location return true since we should add penalty
        if( sbp == layer_sbp ) {
            return true;
        }
    }
    // otherwise we should add it to the list
    layer_penalty_details[static_cast<size_t>( level )].covered_sub_parts.push_back( sbp );

    return false;
}

bool encumbrance_data::add_sub_location(
    const layer_level level, const sub_bodypart_str_id sbp )
{
    for( const sub_bodypart_id &layer_sbp : layer_penalty_details[static_cast<size_t>
            ( level )].covered_sub_parts ) {
        // if we find a location return true since we should add penalty
        if( sbp.id() == layer_sbp ) {
            return true;
        }
    }
    // otherwise we should add it to the list
    layer_penalty_details[static_cast<size_t>( level )].covered_sub_parts.push_back( sbp.id() );

    return false;
}

std::string body_part_name( const bodypart_id &bp, int number )
{
    // See comments in `body_part_type::load` about why these two strings are
    // not a single translation object with plural enabled.
    return number > 1 ? bp->name_multiple.translated() : bp->name.translated();
}

std::string body_part_name_accusative( const bodypart_id &bp, int number )
{
    // See comments in `body_part_type::load` about why these two strings are
    // not a single translation object with plural enabled.
    return number > 1 ? bp->accusative_multiple.translated() : bp->accusative.translated();
}

std::string body_part_name_as_heading( const bodypart_id &bp, int number )
{
    // See comments in `body_part_type::load` about why these two strings are
    // not a single translation object with plural enabled.
    return number > 1 ? bp->name_as_heading_multiple.translated() : bp->name_as_heading.translated();
}

std::string body_part_hp_bar_ui_text( const bodypart_id &bp )
{
    return bp->hp_bar_ui_text.translated();
}

std::string encumb_text( const bodypart_id &bp )
{
    return bp->encumb_text.translated();
}

body_part_set body_part_set::unify_set( const body_part_set &rhs )
{
    for( const bodypart_str_id &i : rhs ) {
        if( !test( i ) ) {
            set( i );
        }
    }
    return *this;
}

body_part_set body_part_set::intersect_set( const body_part_set &rhs )
{
    body_part_set temp;
    for( const bodypart_str_id &j : rhs ) {
        if( test( j ) ) {
            temp.set( j );
        }
    }
    clear();
    unify_set( temp );
    return *this;
}

body_part_set body_part_set::substract_set( const body_part_set &rhs )
{
    for( const bodypart_str_id &j : rhs ) {
        if( test( j ) ) {
            reset( j );
        }
    }
    return *this;
}

body_part_set body_part_set::make_intersection( const body_part_set &rhs ) const
{
    body_part_set new_intersection;
    new_intersection.unify_set( *this );
    return new_intersection.intersect_set( rhs );
}

void body_part_set::fill( const std::vector<bodypart_id> &bps )
{
    for( const bodypart_id &bp : bps ) {
        parts.insert( bp.id() );
    }
}

void body_part_set::serialize( JsonOut &s ) const
{
    s.write( parts );
}

void body_part_set::deserialize( const JsonValue &s )
{
    s.read( parts );
}
