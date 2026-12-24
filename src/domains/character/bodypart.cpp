#include "domains/character/bodypart.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/combat/damage.h"
#include "domains/systems/enums.h"
#include "domains/systems/flat_set.h"
#include "domains/systems/translation.h"
#include "domains/systems/weighted_list.h"
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>
#include "domains/systems/calendar.h"
#include "domains/systems/debug.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "domains/systems/localized_comparator.h"
#include "sim/scripting/domain_content_registries.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/systems/messages.h"
#include "domains/systems/rng.h"
#include "domains/character/subbodypart.h"
#include "domains/systems/type_id.h"
#include "domains/character/wound.h"

const bodypart_str_id body_part_arm_l( "arm_l" );
const bodypart_str_id body_part_arm_r( "arm_r" );
const bodypart_str_id body_part_eyes( "eyes" );
const bodypart_str_id body_part_foot_l( "foot_l" );
const bodypart_str_id body_part_foot_r( "foot_r" );
const bodypart_str_id body_part_hand_l( "hand_l" );
const bodypart_str_id body_part_hand_r( "hand_r" );
const bodypart_str_id body_part_head( "head" );
const bodypart_str_id body_part_leg_l( "leg_l" );
const bodypart_str_id body_part_leg_r( "leg_r" );
const bodypart_str_id body_part_mouth( "mouth" );
const bodypart_str_id body_part_torso( "torso" );

side opposite_side( side s )
{
    switch( s ) {
        case side::BOTH:
            return side::BOTH;
        case side::LEFT:
            return side::RIGHT;
        case side::RIGHT:
            return side::LEFT;
        case side::num_sides:
            debugmsg( "invalid side %d", static_cast<int>( s ) );
            break;
    }

    return s;
}

namespace io
{

template<>
std::string enum_to_string<side>( side data )
{
    switch( data ) {
        // *INDENT-OFF*
        case side::LEFT: return "left";
        case side::RIGHT: return "right";
        case side::BOTH: return "both";
        // *INDENT-ON*
        case side::num_sides:
            break;
    }
    cata_fatal( "Invalid side" );
}

template<>
std::string enum_to_string<bp_type>( bp_type data )
{
    switch( data ) {
        // *INDENT-OFF*
        case bp_type::arm: return "arm";
        case bp_type::other: return "other";
        case bp_type::foot: return "foot";
        case bp_type::hand: return "hand";
        case bp_type::head: return "head";
        case bp_type::leg: return "leg";
        case bp_type::mouth: return "mouth";
        case bp_type::sensor: return "sensor";
        case bp_type::tail: return "tail";
        case bp_type::torso: return "torso";
        case bp_type::wing: return "wing";
            // *INDENT-ON*
        case bp_type::num_types:
            break;
    }
    cata_fatal( "Invalid body part type." );
}

} // namespace io

namespace
{

generic_factory<body_part_type> body_part_factory( "body part" );
generic_factory<limb_score> limb_score_factory( "limb score" );

// groups all the bodypart into a shared bucket
std::unordered_map<bodypart_str_id, std::vector<bodypart_str_id>> combined_similar_bodyparts;
std::unordered_set<json_character_flag> known_bodypart_flags;
bool known_bodypart_flags_ready = false;

void rebuild_known_bodypart_flags()
{
    known_bodypart_flags.clear();
    for( const body_part_type &part : body_part_factory.get_all() ) {
        for( const json_character_flag &flag : part.flags ) {
            known_bodypart_flags.insert( flag );
        }
        for( const json_character_flag &flag : part.conditional_flags ) {
            known_bodypart_flags.insert( flag );
        }
    }
    known_bodypart_flags_ready = true;
}

} // namespace

bool ccb::domains::character::any_body_part_type_has_flag( const json_character_flag &flag )
{
    if( !known_bodypart_flags_ready ) {
        return true;
    }
    return known_bodypart_flags.find( flag ) != known_bodypart_flags.end();
}

generic_factory<limb_score> &ccb::domains::registries::limb_score_registry()
{
    return limb_score_factory;
}

generic_factory<body_part_type> &ccb::domains::registries::body_part_registry()
{
    return body_part_factory;
}

void ccb::domains::registries::refresh_body_part_similarity_cache()
{
    combined_similar_bodyparts.clear();
    for( const body_part_type &part : body_part_factory.get_all() ) {
        if( part.similar_bodypart.has_value() ) {
            combined_similar_bodyparts[*part.similar_bodypart].emplace_back( part.id );
            combined_similar_bodyparts[part.id].emplace_back( *part.similar_bodypart );
        }
    }
}

void ccb::domains::registries::refresh_body_part_wound_cache()
{
    for( body_part_type &part : body_part_factory.get_all_mod() ) {
        part.potential_wounds.clear();
    }

    for( body_part_type &part : body_part_factory.get_all_mod() ) {
        for( const wound_type &wound_def : wound_type::get_all() ) {
            if( wound_def.allowed_on_bodypart( part.id ) ) {
                const bp_wounds candidate = {
                    wound_def.id, wound_def.damage_types, wound_def.damage_required
                };
                part.potential_wounds.add( candidate, wound_def.weight );
            }
        }
    }
}

/** @relates string_id */
template<>
const limb_score &string_id<limb_score>::obj() const
{
    return limb_score_factory.obj( *this );
}

/** @relates string_id */
template<>
bool string_id<limb_score>::is_valid() const
{
    return limb_score_factory.is_valid( *this );
}

void limb_score::load_limb_scores( const JsonObject &jo, const std::string &src )
{
    limb_score_factory.load( jo, src );
}

void limb_score::finalize_all()
{
    limb_score_factory.finalize();
}

void limb_score::reset()
{
    limb_score_factory.reset();
}

const std::vector<limb_score> &limb_score::get_all()
{
    return limb_score_factory.get_all();
}

void limb_score::load( const JsonObject &jo, std::string_view )
{
    mandatory( jo, was_loaded, "id", id );
    mandatory( jo, was_loaded, "name", _name );
    optional( jo, was_loaded, "affected_by_wounds", wound_affect, true );
    optional( jo, was_loaded, "affected_by_encumb", encumb_affect, true );
}

/**@relates string_id*/
template<>
bool string_id<body_part_type>::is_valid() const
{
    return body_part_factory.is_valid( *this );
}

/** @relates int_id */
template<>
bool int_id<body_part_type>::is_valid() const
{
    return body_part_factory.is_valid( *this );
}

/**@relates string_id*/
template<>
const body_part_type &string_id<body_part_type>::obj() const
{
    return body_part_factory.obj( *this );
}

/** @relates int_id */
template<>
const body_part_type &int_id<body_part_type>::obj() const
{
    return body_part_factory.obj( *this );
}

/** @relates int_id */
template<>
const bodypart_str_id &int_id<body_part_type>::id() const
{
    return body_part_factory.convert( *this );
}

/**@relates string_id*/
template<>
bodypart_id string_id<body_part_type>::id() const
{
    return body_part_factory.convert( *this, bodypart_id( 0 ) );
}

/** @relates int_id */
template<>
int_id<body_part_type>::int_id( const string_id<body_part_type> &id ) : _id( id.id() ) {}

const bodypart_str_id &convert_bp( body_part bp )
{
    static const std::vector<bodypart_str_id> body_parts = {
        body_part_torso,
        body_part_head,
        body_part_eyes,
        body_part_mouth,
        body_part_arm_l,
        body_part_arm_r,
        body_part_hand_l,
        body_part_hand_r,
        body_part_leg_l,
        body_part_leg_r,
        body_part_foot_l,
        body_part_foot_r,
        bodypart_str_id::NULL_ID(),
    };
    if( bp > num_bp || bp < bp_torso ) {
        debugmsg( "Invalid body part token %d", bp );
        return body_parts[ num_bp ];
    }

    return body_parts[static_cast<size_t>( bp )];
}

void body_part_type::load_bp( const JsonObject &jo, const std::string &src )
{
    body_part_factory.load( jo, src );
}

bp_type body_part_type::primary_limb_type() const
{
    return _primary_limb_type;
}

bool body_part_type::has_type( const bp_type &type ) const
{
    return limbtypes.count( type ) > 0;
}

bool body_part_type::has_flag( const json_character_flag &flag ) const
{
    return flags.count( flag ) > 0;
}

sub_bodypart_id body_part_type::random_sub_part( bool secondary,
        const ccb::sim::WorldRuntime *world ) const
{
    int total_weight = 0;
    for( const sub_bodypart_str_id &bp : sub_parts ) {
        // filter for secondary sub locations
        if( secondary == bp->secondary ) {
            total_weight += bp->max_coverage;
        }
    }
    int roll = ccb::sim::random::range( world,  1, total_weight );
    for( const sub_bodypart_str_id &bp : sub_parts ) {
        // filter for secondary sub locations
        if( secondary == bp->secondary ) {
            if( roll <= bp->max_coverage ) {
                return bp.id();
            }
            roll = roll - bp->max_coverage;
        }
    }
    // should never get here
    return sub_bodypart_id();
}

const std::vector<body_part_type> &body_part_type::get_all()
{
    return body_part_factory.get_all();
}

void body_part_type::reset()
{
    body_part_factory.reset();
    known_bodypart_flags.clear();
    known_bodypart_flags_ready = false;
}

void body_part_type::finalize_all()
{
    body_part_factory.stable_partition_after_null( []( const body_part_type & part ) {
        return part.token != body_part::num_bp;
    } );
    body_part_factory.finalize();
    ccb::domains::registries::refresh_body_part_similarity_cache();
    rebuild_known_bodypart_flags();
}

void body_part_type::finalize()
{
    if( !damage.empty() ) {
        unarmed_bonus = true;
    }

    potential_wounds.clear();
    for( const wound_type &wd : wound_type::get_all() ) {
        if( wd.allowed_on_bodypart( id ) ) {
            const bp_wounds bpw = { wd.id, wd.damage_types, wd.damage_required };
            potential_wounds.add( bpw, wd.weight );
        }
    }

    finalize_damage_map( armor.resist_vals );

    // populate combined_similar_bodyparts
    if( similar_bodypart.has_value() ) {
        // `head` is similar to `head_dragonfly`
        combined_similar_bodyparts[similar_bodypart.value()].emplace_back( id );
        // `head_dragonfly` is similar to `head`
        combined_similar_bodyparts[id].emplace_back( similar_bodypart.value() );
    }

}

void body_part_type::check_consistency()
{
    for( const body_part bp : all_body_parts ) {
        const bodypart_str_id &legacy_bp = convert_bp( bp );
        if( !legacy_bp.is_valid() ) {
            debugmsg( "Mandatory body part %s was not loaded", legacy_bp.c_str() );
        }
    }

    body_part_factory.check();
}

void body_part_type::check() const
{
    const body_part_type &under_token = convert_bp( token ).obj();
    if( this != &under_token && token != body_part::num_bp ) {
        debugmsg( "Body part %s has duplicate token %d, mapped to %s", id.c_str(), token,
                  under_token.id.c_str() );
    }

    if( !id.is_null() && main_part.is_null() ) {
        debugmsg( "Body part %s has unset main part", id.c_str() );
    }

    if( !id.is_null() && opposite_part.is_null() ) {
        debugmsg( "Body part %s has unset opposite part", id.c_str() );
    }

    if( !main_part.is_valid() ) {
        debugmsg( "Body part %s has invalid main part %s.", id.c_str(), main_part.c_str() );
    }

    if( !opposite_part.is_valid() ) {
        debugmsg( "Body part %s has invalid opposite part %s.", id.c_str(), opposite_part.c_str() );
    } else if( opposite_part->opposite_part != id ) {
        debugmsg( "Bodypart %s has opposite part %s, but it's opposite part is not %s but %s!",
                  id.str(), opposite_part.str(), id.str(), opposite_part->opposite_part.str() );
    }

    for( const std::pair<const limb_score_id, bp_limb_score> &bpls : limb_scores ) {
        if( !bpls.first.is_valid() ) {
            debugmsg( "Body part %s has invalid limb score %s.", id.str(), bpls.first.str() );
        }
        if( bpls.second.score > bpls.second.max ) {
            debugmsg( "Body part %s has higher %s score than max.", id.str(), bpls.first.str() );
        }
    }

    for( const std::pair<const damage_type_id, float> &dt : armor.resist_vals ) {
        if( !dt.first.is_valid() ) {
            debugmsg( "Invalid armor type \"%s\" for body part %s", dt.first.c_str(), id.c_str() );
        }
    }

    for( const damage_unit &dt : damage.damage_units ) {
        if( !dt.type.is_valid() ) {
            debugmsg( "Invalid unarmed_damage type \"%s\" for body part %s", dt.type.c_str(), id.c_str() );
        }
    }

    // Check that connected_to leads eventually to the root bodypart (currently always head),
    // without any loops
    std::unordered_set<bodypart_str_id> visited = { id };
    bodypart_str_id next = connected_to;
    while( !visited.count( next ) ) {
        visited.insert( next );
        next = next->connected_to;
    }

    if( next != next->connected_to ) {
        debugmsg( "Loop in body part connectedness starting from %s", id.str() );
    }

    if( !windage_effect.is_valid() ) {
        debugmsg( "Body part %s has invalid windage_effect %s", id.c_str(), windage_effect.c_str() );
    }
    if( !no_power_effect.is_valid() ) {
        debugmsg( "Body part %s has invalid no_power_effect %s", id.c_str(), no_power_effect.c_str() );
    }
}

std::vector<bodypart_str_id> body_part_type::get_all_combined_similar_bodyparts() const
{
    const auto found = combined_similar_bodyparts.find( id );

    if( found != combined_similar_bodyparts.end() ) {
        return found->second;
    }

    return std::vector<bodypart_str_id>();
}
