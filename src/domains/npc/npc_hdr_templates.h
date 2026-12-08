#pragma once
#ifndef CATA_SRC_NPC_HDR_TEMPLATES_H
#define CATA_SRC_NPC_HDR_TEMPLATES_H

#include <iosfwd>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "domains/systems/coordinates.h"
#include "domains/dialogue/dialogue_chatbin.h"
#include "domains/map/map_scale_constants.h"
#include "domains/npc/npc_hdr_class.h" // IWYU pragma: export
#include "domains/npc/npc_hdr_types.h" // IWYU pragma: export
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"

class JsonObject;
namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

/** An NPC with standard stats */
class standard_npc : public npc
{
    public:
        explicit standard_npc( ccb::sim::WorldRuntime *rt,
                               const std::string &name = "",
                               const tripoint_bub_ms &pos = tripoint_bub_ms( HALF_MAPSIZE_X, HALF_MAPSIZE_Y, 0 ),
                               const std::vector < itype_id > &clothing = {},
                               int sk_lvl = 4, int s_str = 8, int s_dex = 8, int s_int = 8, int s_per = 8 );
};

// instances of this can be accessed via string_id<npc_template>.
class npc_template
{
    public:
        npc_template() = default;

        npc guy;
        dialogue_chatbin_snippets snippets;
        translation name_unique;
        translation name_suffix;
        translation temp_suffix;
        enum class gender : int {
            random,
            male,
            female
        };
        gender gender_override = gender::random;
        std::optional < int > age;
        std::optional < int > height;
        std::optional < int > str;
        std::optional < int > dex;
        std::optional < int > intl;
        std::optional < int > per;
        std::optional < npc_personality > personality;

        static void load( const JsonObject &jsobj, std::string_view src );
        static void reset();
        static void check_consistency();

        static std::map < npc_template_id, npc_template > &get_npc_templates();
};

std::ostream &operator<< ( std::ostream &os, const npc_need &need );

#endif // CATA_SRC_NPC_HDR_TEMPLATES_H
