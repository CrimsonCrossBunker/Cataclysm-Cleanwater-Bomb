#include "domains/character/mood_face.h"

#include "domains/systems/type_id.h"
#include <algorithm>
#include <optional>

#include "domains/systems/flexbuffer_json.h"
#include "domains/character/character.h"
#include "domains/systems/generic_factory.h"
#include "sim/scripting/domain_content_registries.h"
#include "domains/character/mutation.h"
#include "domains/systems/options.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/player_session_state.h"

#include "sim/world/world_runtime.h"
static const mood_face_id mood_face_DEFAULT( "DEFAULT" );
static const mood_face_id mood_face_DEFAULT_HORIZONTAL( "DEFAULT_HORIZONTAL" );

namespace
{
generic_factory<mood_face> mood_face_factory( "mood_face" );
} // namespace

generic_factory<mood_face> &ccb::domains::registries::mood_face_registry()
{
    return mood_face_factory;
}

template<>
const mood_face &mood_face_id::obj() const
{
    return mood_face_factory.obj( *this );
}

/** @relates string_id */
template<>
bool mood_face_id::is_valid() const
{
    return mood_face_factory.is_valid( *this );
}

void mood_face::load_mood_faces( const JsonObject &jo, const std::string &src )
{
    mood_face_factory.load( jo, src );
}

void mood_face::finalize_all()
{
    mood_face_factory.finalize();
}

void mood_face::reset()
{
    mood_face_factory.reset();
}

void mood_face::load( const JsonObject &jo, std::string_view )
{
    mandatory( jo, was_loaded, "values", values_ );
    std::sort( values_.begin(), values_.end(),
    []( const mood_face_value & valueA, const mood_face_value & valueB ) {
        return valueA.value() > valueB.value();
    } );
}

const std::vector<mood_face> &mood_face::get_all()
{
    return mood_face_factory.get_all();
}

void mood_face_value::load( const JsonObject &jo )
{
    mandatory( jo, was_loaded, "value", value_ );
    mandatory( jo, was_loaded, "face", face_ );
}

void mood_face_value::deserialize( const JsonObject &jo )
{
    load( jo );
}

const mood_face_id &ccb::domains::character::character_mood_face(
    const Character &who, const bool clear_cache )
{
    const PlayerSessionState *const ps = player_session_ptr( who );
    static const mood_face_id fallback_default = mood_face_DEFAULT;
    if( ps == nullptr ) {
        return fallback_default;
    }
    const bool option_horizontal = options_manager::get_option<std::string>(
                                       who.world() != nullptr ? who.world()->options() : nullptr,
                                       "MORALE_STYLE" ) == "horizontal";

    if( clear_cache ) {
        ps->mood_face_cache.reset();
    }

    if( ps->mood_face_cache.has_value() && ps->mood_face_horizontal == option_horizontal ) {
        return ps->mood_face_cache.value();
    }

    ps->mood_face_horizontal = option_horizontal;
    std::string face_type;
    for( const trait_id &mut : ccb::domains::character::get_functioning_mutations( who ) ) {
        if( !mut->threshold ) {
            continue;
        }
        face_type = mut.str();
        break;
    }

    // Valid: DEFAULT and DEFAULT_HORIZONTAL
    if( face_type.empty() ) {
        face_type = "DEFAULT";
    }

    if( ps->mood_face_horizontal ) {
        face_type.append( "_HORIZONTAL" );
    }

    // Valid: THRESH_MUT and THRESH_MUT_HORIZONTAL
    // Example: THRESH_BIRD and THRESH_BIRD_HORIZONTAL
    for( const mood_face &face_id : mood_face::get_all() ) {
        if( face_id.getId().str() == face_type ) {
            ps->mood_face_cache = face_id.getId();
            break;
        }
    }

    // If we didn't get it first try, we're not getting it again
    if( !ps->mood_face_cache.has_value() ) {
        if( ps->mood_face_horizontal ) {
            ps->mood_face_cache = mood_face_DEFAULT_HORIZONTAL;
        } else {
            ps->mood_face_cache = mood_face_DEFAULT;
        }
    }

    return ps->mood_face_cache.value();
}
