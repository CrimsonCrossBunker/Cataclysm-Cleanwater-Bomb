#include "domains/systems/string_input_params.h"

#include "domains/systems/generic_factory.h"
#include "domains/systems/json.h"

string_input_params string_input_params::parse_string_input_params( const JsonObject &jo )
{
    string_input_params p;
    optional( jo, false, "title", p.title );
    optional( jo, false, "description", p.description );
    optional( jo, false, "default_text", p.default_text );
    optional( jo, false, "identifier", p.identifier );
    return p;
}
