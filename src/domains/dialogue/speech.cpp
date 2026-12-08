#include "domains/dialogue/speech.h"
#include "sim/scripting/domain_content_registries.h" // IWYU pragma: keep

#include <map>
#include <string>
#include <utility>
#include <vector>

#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/rng.h"

static std::map<std::string, std::vector<SpeechBubble>> speech;

static SpeechBubble nullSpeech = { no_translation( "INVALID SPEECH" ), 0 };

void load_speech( const JsonObject &jo )
{
    translation sound;
    jo.read( "sound", sound );
    const int volume = jo.get_int( "volume" );
    for( const std::string &label : jo.get_tags( "speaker" ) ) {
        speech[label].emplace_back( SpeechBubble{ sound, volume } );
    }
}

void reset_speech()
{
    speech.clear();
}

const SpeechBubble &get_speech( const std::string &label,
                                const ccb::sim::WorldRuntime *world )
{
    const std::map<std::string, std::vector<SpeechBubble> >::iterator speech_type = speech.find(
                label );

    if( speech_type == speech.end() || speech_type->second.empty() ) {
        // Bad lookup, return a fake sound, also warn?
        return nullSpeech;
    }

    return random_entry_ref( world,  speech_type->second );
}

const std::vector<SpeechBubble> *ccb::domains::registries::speech_registry_find(
    const std::string_view label )
{
    const auto found = speech.find( std::string( label ) );
    return found == speech.end() ? nullptr : &found->second;
}

std::vector<std::pair<std::string, std::vector<SpeechBubble>>>
ccb::domains::registries::speech_registry_snapshot()
{
    std::vector<std::pair<std::string, std::vector<SpeechBubble>>> result;
    result.reserve( speech.size() );
    for( const auto &[label, lines] : speech ) {
        result.emplace_back( label, lines );
    }
    return result;
}

void ccb::domains::registries::speech_registry_set(
    const std::string &label, std::vector<SpeechBubble> lines )
{
    speech[label] = std::move( lines );
}

void ccb::domains::registries::speech_registry_erase( const std::string_view label )
{
    speech.erase( std::string( label ) );
}
