#pragma once
#ifndef CATA_SRC_SPEECH_H
#define CATA_SRC_SPEECH_H

#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/systems/translation.h"

class JsonObject;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

struct SpeechBubble {
    translation text;
    int volume = 0;
};

void load_speech( const JsonObject &jo );
void reset_speech();
const SpeechBubble &get_speech( const std::string &label,
                                const ccb::sim::WorldRuntime *world = nullptr );

namespace cata::lua_platform::detail
{
const std::vector<SpeechBubble> *speech_registry_find( std::string_view label );
std::vector<std::pair<std::string, std::vector<SpeechBubble>>> speech_registry_snapshot();
void speech_registry_set( const std::string &label, std::vector<SpeechBubble> lines );
void speech_registry_erase( std::string_view label );
} // namespace cata::lua_platform::detail

#endif // CATA_SRC_SPEECH_H
