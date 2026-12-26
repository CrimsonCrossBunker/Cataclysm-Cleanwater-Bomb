#pragma once
#ifndef CATA_SRC_CREATURE_RENDER_VIEW_H
#define CATA_SRC_CREATURE_RENDER_VIEW_H

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "domains/systems/color_grading_mask.h"
#include "domains/map/coords_fwd.h"

class Character;
class Creature;
class map;
class monster;
enum class FacingDirection;

// Owned character state snapshot used by tileset UV state modifiers.
// Ported from Cataclysm-BN PR #7929 (character_state_provider) by AzmodiusX (Jarreth Weiler).
// License: CC-BY-SA-3.0
struct character_state_snapshot {
    std::string movement_mode = "walk";
    bool downed = false;
    bool lying_down = false;
    std::string activity = "none";
    std::string body_size = "medium";
};

// Owned appearance values. No actor, worn item, mutation, tileset or SDL pointer
// survives capture; tile/category/overlay resolution belongs to the renderer.
struct entity_render_view {
    std::string body;
    std::string category;
    int rotation = -2;
    bool male = true;
    bool stack_overlays = false;
    std::vector<std::pair<std::string, std::string>> overlays;
    std::vector<std::optional<color_grading_mask>> overlay_masks;
    std::optional<color_grading_mask> color_grading;
    std::optional<character_state_snapshot> state_modifiers;
};

entity_render_view capture_character_render_view( const Character &ch,
        FacingDirection facing_override );
entity_render_view capture_monster_overlay_view( const monster &mon );
bool is_creature_overlay_icon( const std::string &id );

// The owner resolves visibility, underwater fallback, mount/summoner/avatar
// appearance and disposition. The renderer only consumes these values, in the
// same rider/body/effect/icon order as the legacy draw path.
struct creature_render_view {
    std::string body;
    std::string variant;
    std::string species;
    std::string ridden_body;
    std::optional<color_grading_mask> color_grading;
    std::optional<entity_render_view> rider;
    std::optional<entity_render_view> character;
    std::optional<entity_render_view> monster_overlays;
    std::string disposition;
    int rotation = -2;
    bool special = false;
    bool overridden = false;
    bool character_result = false;
};

// Owner-only disposition query; returns an owned icon id, empty for the avatar.
std::string capture_creature_disposition( const map &here, Character &observer,
        const Creature &actor );

// Owner-only capture entry. The returned view can outlive every input actor.
std::optional<creature_render_view> capture_creature_render_view( const map &here,
        Character &observer, const Creature *critter, const tripoint_bub_ms &pos, bool invisible );

#endif // CATA_SRC_CREATURE_RENDER_VIEW_H
