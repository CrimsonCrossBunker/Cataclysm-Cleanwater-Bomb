#include "domains/systems/end_screen.h"

#include <string>
#include <string_view>
#include <vector>

#include "domains/dialogue/dialogue.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "sim/scripting/domain_content_registries.h"
#include "domains/systems/type_id.h"

namespace
{
generic_factory<end_screen> end_screen_factory( "end_screen" );
} // namespace

generic_factory<end_screen> &ccb::domains::registries::end_screen_registry()
{
    return end_screen_factory;
}

template<>
const end_screen &string_id<end_screen>::obj()const
{
    return end_screen_factory.obj( *this );
}

template<>
bool string_id<end_screen>::is_valid() const
{
    return end_screen_factory.is_valid( *this );
}

void end_screen::load_end_screen( const JsonObject &jo, const std::string &src )
{
    end_screen_factory.load( jo, src );
}

void end_screen::reset()
{
    end_screen_factory.reset();
}

void end_screen::load( const JsonObject &jo, std::string_view )
{
    mandatory( jo, was_loaded, "id", id );
    mandatory( jo, was_loaded, "picture_id", picture_id );
    mandatory( jo, was_loaded, "priority", priority );
    if( jo.has_member( "condition" ) ) {
        jo.throw_error_at( "condition", "End screen JSON conditions are retired; use Lua end screen handlers" );
    }
    condition = []( const const_dialogue & ) {
        return false;
    };

    optional( jo, was_loaded, "added_info", added_info );
    optional( jo, was_loaded, "last_words_label", last_words_label );
}

const std::vector<end_screen> &end_screen::get_all()
{
    return end_screen_factory.get_all();
}
