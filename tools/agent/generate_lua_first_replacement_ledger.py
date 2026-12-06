#!/usr/bin/env python3
"""Generate the exact Lua-first disposition ledger from checked inventories."""

from __future__ import annotations

import argparse
import json
from pathlib import Path

import yaml

try:
    from migration_todo import (
        TODO_CLASSIFICATIONS,
        TodoCategory,
        validate_todo_category,
    )
except ModuleNotFoundError:
    from tools.agent.migration_todo import (
        TODO_CLASSIFICATIONS,
        TodoCategory,
        validate_todo_category,
    )


ROOT = Path(__file__).resolve().parents[2]
OUTPUT = ROOT / "ai" / "lua-first-replacement-ledger.yml"


def classify_migration_todo(category: object) -> TodoCategory:
    """Return an explicitly supplied, validated per-TODO category."""
    return validate_todo_category(category)


def migration_todo_policy() -> dict:
    """Describe per-TODO policy independently from selector verification."""
    return {
        "scope": "individual_migration_todo",
        "orthogonal_to": "selector_disposition_and_verification_status",
        "unclassified": "error",
        "platform_core_input": "platform_gap",
        "classifications": [
            {
                "id": category,
                "platform_core_input": values["platform_core_input"],
                "definition": values["definition"],
            }
            for category, values in TODO_CLASSIFICATIONS.items()
        ],
    }


INVENTORIES = {
    "json-object-types": (
        ROOT / "data/reference/json/ccb_json_object_types.json",
        "type",
    ),
    "eoc-conditions": (
        ROOT / "data/reference/json/ccb_eoc_conditions.json",
        "key",
    ),
    "eoc-effects": (
        ROOT / "data/reference/json/ccb_eoc_effects.json",
        "key",
    ),
}
INVENTORY_PATHS = {
    inventory: path.relative_to(ROOT).as_posix()
    for inventory, (path, _selector) in INVENTORIES.items()
}

CONTROL_FLOW = {
    "and",
    "get_condition",
    "or",
    "not",
    "if",
    "nothing",
    "set_condition",
    "switch",
    "test_eoc",
}

# JSON object types remain unverified. Promote exact selectors only after
# recording native behavior and real inventory evidence; source presence or
# a previous local run is not enough. EOC acceptance is recorded separately.
IMPLEMENTED_VERIFIED = frozenset()
BOUNDED_IMPLEMENTED_VERIFIED = frozenset()

# Exact, complete EOC selector scopes accepted against native behavior and real
# content. is_day is parameterless: f_is_day and the public environment query
# both use is_night(calendar::turn), including twilight. The native gate
# compares the installed Lua service at calendar boundaries; migration uses
# direct and negated conditions from TALK_TEST.json. This is not a promotion of
# other environment predicates or of the surrounding content's migration.
VERIFIED_EOC = {
    ("eoc-conditions", "is_day"): {
        "target": "services.gameplay.environment",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime_services.cpp",
            "tests/lua_platform_day_semantic_test.cpp",
            "tools/migrate_lua_first.py",
            "tools/test_migrate_lua_first.py",
            "data/lua/types/ccb_platform_v1.d.lua",
        ],
    },
}

IMPLEMENTED_JSON = {
    "monster_adjustment": {
        "target": "content.monsters",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/creatures/monstergenerator.cpp",
            "src/scripting/lua_platform/lua_platform_content.h",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "trait_group": {
        "target": "content.trait-groups",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/character/mutation_data.cpp",
            "src/domains/character/trait_group.h",
            "src/scripting/lua_platform/lua_platform_content.h",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "profession_blacklist": {
        "target": "content.blacklists",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/scripting/lua_platform/lua_platform_content.h",
            "src/domains/systems/profession.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "ITEM_BLACKLIST": {
        "target": "content.blacklists",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/scripting/lua_platform/lua_platform_content.h",
            "src/domains/items/item_factory.cpp",
            "src/domains/systems/scenario.cpp",
            "src/domains/savegame/savegame_json.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "SCENARIO_BLACKLIST": {
        "target": "content.blacklists",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/scripting/lua_platform/lua_platform_content.h",
            "src/domains/items/item_factory.cpp",
            "src/domains/systems/scenario.cpp",
            "src/domains/savegame/savegame_json.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "charge_removal_blacklist": {
        "target": "content.blacklists",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/scripting/lua_platform/lua_platform_content.h",
            "src/domains/items/item_factory.cpp",
            "src/domains/systems/scenario.cpp",
            "src/domains/savegame/savegame_json.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "temperature_removal_blacklist": {
        "target": "content.blacklists",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/scripting/lua_platform/lua_platform_content.h",
            "src/domains/items/item_factory.cpp",
            "src/domains/systems/scenario.cpp",
            "src/domains/savegame/savegame_json.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "bionic_migration": {
        "target": "content.migrations",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/scripting/lua_platform/lua_platform_content.h",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "effect_migration": {
        "target": "content.migrations",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/scripting/lua_platform/lua_platform_content.h",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "field_type_migration": {
        "target": "content.migrations",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/scripting/lua_platform/lua_platform_content.h",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "oter_id_migration": {
        "target": "content.migrations",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/scripting/lua_platform/lua_platform_content.h",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "overmap_special_migration": {
        "target": "content.migrations",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/scripting/lua_platform/lua_platform_content.h",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "proficiency_migration": {
        "target": "content.migrations",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/scripting/lua_platform/lua_platform_content.h",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "ter_furn_migration": {
        "target": "content.migrations",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/scripting/lua_platform/lua_platform_content.h",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "trap_migration": {
        "target": "content.migrations",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/scripting/lua_platform/lua_platform_content.h",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "var_migration": {
        "target": "content.migrations",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/scripting/lua_platform/lua_platform_content.h",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "vehicle_part_migration": {
        "target": "content.migrations",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/scripting/lua_platform/lua_platform_content.h",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "speech": {
        "target": "content.speech-pools",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/dialogue/speech.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "connect_group": {
        "target": "content.connect-groups",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/map/mapdata.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "construction_category": {
        "target": "content.construction-categories",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/crafting/construction_category.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "construction_group": {
        "target": "content.construction-groups",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/crafting/construction_group.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "fault_group": {
        "target": "content.fault-groups",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/items/fault.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "monster_flag": {
        "target": "content.monster-flags",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/creatures/monstergenerator.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "vehicle_group": {
        "target": "content.vehicle-groups",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/vehicles/vehicle_group.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "activity_type": {
        "target": "content.activity-types",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/activities/activity_type.cpp",
            "src/activities/player_activity.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "anatomy": {
        "target": "content.anatomies",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/character/anatomy.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "butchery_requirement": {
        "target": "content.butchery-requirements",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/crafting/butchery_requirements.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "item_action": {
        "target": "content.item-actions",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/items/item_action.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "vehicle_color_palette": {
        "target": "content.vehicle-color-palettes",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/vehicles/vehicle_palette.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "overmap_connection": {
        "target": "content.overmap-connections",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/worldgen/overmap_connection.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "attack_vector": {
        "target": "content.attack-vectors",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/character/martialarts.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "bash_damage_profile": {
        "target": "content.bash-damage-profiles",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/map/map_accessories.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "damage_info_order": {
        "target": "content.damage-info-presentation",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/combat/damage.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "help": {
        "target": "content.help-topics",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/legacy_frontends/menus/help.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "mutation_category": {
        "target": "content.mutation-categories",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/character/mutation_data.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "oter_vision": {
        "target": "content.overmap-vision",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/worldgen/overmap_terrain.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "overmap_land_use_code": {
        "target": "content.overmap-land-use-codes",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/worldgen/overmap_terrain.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "rotatable_symbol": {
        "target": "content.rotatable-symbols",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/systems/rotatable_symbols.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "vehicle_part_category": {
        "target": "content.vehicle-part-categories",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/vehicles/veh_type.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "vehicle_part_location": {
        "target": "content.vehicle-part-locations",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/vehicles/vehicle_part_location.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "SPECIES": {
        "target": "content.species",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/creatures/monstergenerator.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "emit": {
        "target": "content.emissions",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/map/emit.cpp",
            "src/domains/map/map_field.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "magic_type": {
        "target": "content.magic-types",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/systems/magic_type.cpp",
            "src/domains/systems/magic.cpp",
            "src/activities/activity_actor.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "playlist": {
        "target": "content.playlists",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/sdlsound.cpp",
            "src/domains/systems/sounds.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "named_color": {
        "target": "content.named-colors",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/systems/hsv_color.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "speed_description": {
        "target": "content.speed-descriptions",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/systems/speed_description.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "overlay_order": {
        "target": "content.overlay-order",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/systems/overlay_ordering.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "profession_group": {
        "target": "content.profession-groups",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/systems/profession_group.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "ammunition_type": {
        "target": "content.ammunition-types",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/items/ammo.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "disease_type": {
        "target": "content.disease-types",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/character/disease.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "harvest_drop_type": {
        "target": "content.harvest-drop-types",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/items/harvest.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "hit_range": {
        "target": "content.hit-range",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/creatures/creature.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "limb_score": {
        "target": "content.limb-scores",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/character/bodypart.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "skill": {
        "target": "content.skills",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/character/skill.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "sub_body_part": {
        "target": "content.sub-body-parts",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/character/subbodypart.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "weapon_category": {
        "target": "content.weapon-categories",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/character/martialarts.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "recipe_category": {
        "target": "content.recipe-categories",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/legacy_frontends/crafting_gui.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "proficiency_category": {
        "target": "content.proficiency-categories",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/character/proficiency.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "skill_display_type": {
        "target": "content.skill-display-categories",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/character/skill.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "scent_type": {
        "target": "content.scent-types",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/creatures/scent_map.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "sound_effect": {
        "target": "content.sound-effects",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/sdlsound.cpp",
            "src/domains/systems/sounds.cpp",
            "src/domains/systems/sounds.h",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "sound_effect_preload": {
        "target": "content.sound-effects",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/sdlsound.cpp",
            "src/domains/systems/sounds.cpp",
            "src/domains/systems/sounds.h",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "gate": {
        "target": "content.map",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/map/gates.cpp",
            "src/scripting/lua_platform/lua_platform_content.h",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "dream": {
        "target": "content.gameplay",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/character/mutation_data.cpp",
            "src/domains/character/mutation.h",
            "src/scripting/lua_platform/lua_platform_content.h",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "TRAIT_BLACKLIST": {
        "target": "content.blacklists",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/character/mutation_data.cpp",
            "src/domains/creatures/mongroup.cpp",
            "src/scripting/lua_platform/lua_platform_content.h",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "MONSTER_BLACKLIST": {
        "target": "content.blacklists",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/creatures/mongroup.cpp",
            "src/scripting/lua_platform/lua_platform_content.h",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "MONSTER_WHITELIST": {
        "target": "content.blacklists",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/creatures/mongroup.cpp",
            "src/scripting/lua_platform/lua_platform_content.h",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
}

# These catalog families already have a native Lua builder, transaction
# validation, apply/finalize, and rollback path.  They remain
# implemented_unverified until the focused parity corpus is expanded, but
# they are no longer planned work.
_STATIC_CATALOG_EVIDENCE = [
    "src/scripting/lua_platform/lua_platform_runtime.cpp",
    "src/scripting/lua_platform/lua_platform_world_content.cpp",
    "src/scripting/lua_platform/lua_platform_content.h",
    "data/lua/types/ccb_platform_v1.d.lua",
    "tests/lua_platform_test.cpp",
    "tools/migrate_lua_first.py",
    "data/lua/LUA_FIRST_PLATFORM.md",
]
IMPLEMENTED_JSON.update({
    "SPELL": {"target": "content.magic"},
    "bionic": {"target": "content.bionics"},
    "city_building": {"target": "content.map"},
    "enchantment": {"target": "content.enchantments"},
    "faction": {"target": "content.factions"},
    "jmath_function": {"target": "content.state-and-values"},
    "mission_definition": {"target": "content.missions"},
    "mutation": {"target": "content.mutations"},
    "npc": {"target": "content.characters"},
    "npc_class": {"target": "content.characters"},
    "overmap_special": {"target": "content.map"},
    "overmap_terrain": {"target": "content.map"},
    "pp_generator": {"target": "content.map"},
    "profession": {"target": "content.professions"},
    "profession_item_substitutions": {"target": "content.items"},
    "relic_procgen_data": {"target": "content.relics"},
    "ter_furn_transform": {"target": "content.map"},
    "vehicle": {"target": "content.vehicles"},
    "vehicle_part": {"target": "content.vehicles"},
    "vehicle_placement": {"target": "content.vehicles"},
    "vehicle_spawn": {"target": "content.vehicles"},
    "widget": {"target": "content.widgets"},
})
for _entry in IMPLEMENTED_JSON.values():
    if "evidence" not in _entry:
        _entry["evidence"] = list(_STATIC_CATALOG_EVIDENCE)

BOUNDED_IMPLEMENTED_JSON = {
    "event_statistic": {
        "target": "content.events",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/systems/event_statistics.cpp",
            "src/domains/systems/event_statistics.h",
            "src/scripting/lua_platform/lua_platform_content.h",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "tools/test_migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "event_transformation": {
        "target": "content.events",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/systems/event_statistics.cpp",
            "src/domains/systems/event_statistics.h",
            "src/scripting/lua_platform/lua_platform_content.h",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "tools/test_migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "shopkeeper_blacklist": {
        "target": "content.shopkeeper-rules",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/systems/shop_cons_rate.cpp",
            "src/domains/systems/shop_cons_rate.h",
            "src/scripting/lua_platform/lua_platform_content.h",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "shopkeeper_whitelist": {
        "target": "content.shopkeeper-rules",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/systems/shop_cons_rate.cpp",
            "src/domains/systems/shop_cons_rate.h",
            "src/scripting/lua_platform/lua_platform_content.h",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "shopkeeper_consumption_rates": {
        "target": "content.shopkeeper-rules",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/systems/shop_cons_rate.cpp",
            "src/domains/systems/shop_cons_rate.h",
            "src/scripting/lua_platform/lua_platform_content.h",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "region_settings_forest": {
        "target": "content.gameplay",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/worldgen/regional_settings.cpp",
            "src/domains/worldgen/regional_settings.h",
            "src/scripting/lua_platform/lua_platform_content.h",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "region_settings_forest_mapgen": {
        "target": "content.map",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/worldgen/regional_settings.cpp",
            "src/domains/worldgen/regional_settings.h",
            "src/scripting/lua_platform/lua_platform_content.h",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "region_settings_lake": {
        "target": "content.gameplay",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/worldgen/regional_settings.cpp",
            "src/domains/worldgen/regional_settings.h",
            "src/scripting/lua_platform/lua_platform_content.h",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "region_settings_map_extras": {
        "target": "content.map",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/worldgen/regional_settings.cpp",
            "src/domains/worldgen/regional_settings.h",
            "src/scripting/lua_platform/lua_platform_content.h",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "region_settings_ocean": {
        "target": "content.gameplay",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/worldgen/regional_settings.cpp",
            "src/domains/worldgen/regional_settings.h",
            "src/scripting/lua_platform/lua_platform_content.h",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "region_settings_ravine": {
        "target": "content.gameplay",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/worldgen/regional_settings.cpp",
            "src/domains/worldgen/regional_settings.h",
            "src/scripting/lua_platform/lua_platform_content.h",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "region_settings_river": {
        "target": "content.gameplay",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/worldgen/regional_settings.cpp",
            "src/domains/worldgen/regional_settings.h",
            "src/scripting/lua_platform/lua_platform_content.h",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "region_settings_terrain_furniture": {
        "target": "content.map",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/worldgen/regional_settings.cpp",
            "src/domains/worldgen/regional_settings.h",
            "src/scripting/lua_platform/lua_platform_content.h",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "region_settings_forest_trail": {
        "target": "content.gameplay",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/worldgen/regional_settings.cpp",
            "src/domains/worldgen/regional_settings.h",
            "src/scripting/lua_platform/lua_platform_content.h",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "region_settings_highway": {
        "target": "content.gameplay",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/worldgen/regional_settings.cpp",
            "src/domains/worldgen/regional_settings.h",
            "src/scripting/lua_platform/lua_platform_content.h",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "region_settings": {
        "target": "content.gameplay",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/worldgen/regional_settings.cpp",
            "src/domains/worldgen/regional_settings.h",
            "src/scripting/lua_platform/lua_platform_content.h",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "tools/test_migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "option_slider": {
        "target": "content.gameplay",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/scripting/lua_platform/lua_platform_content.h",
            "src/legacy_frontends/options.cpp",
            "src/domains/systems/options.h",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "tools/test_migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "dimension": {
        "target": "content.gameplay",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/scripting/lua_platform/lua_platform_content.h",
            "src/domains/worldgen/overmap_worldgen.cpp",
            "src/domains/worldgen/overmap_worldgen.h",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "tools/test_migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "dimension_region_layout": {
        "target": "content.gameplay",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/scripting/lua_platform/lua_platform_content.h",
            "src/domains/worldgen/overmap_worldgen.cpp",
            "src/domains/worldgen/overmap_worldgen.h",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "tools/test_migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "omt_placeholder": {
        "target": "content.map",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/scripting/lua_platform/lua_platform_content.h",
            "src/domains/worldgen/overmap_map_data_cache.cpp",
            "src/domains/worldgen/overmap_map_data_cache.h",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "tools/test_migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "region_terrain_furniture": {
        "target": "content.map",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/worldgen/regional_settings.cpp",
            "src/domains/worldgen/regional_settings.h",
            "src/scripting/lua_platform/lua_platform_content.h",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "forest_biome_component": {
        "target": "content.gameplay",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/worldgen/regional_settings.cpp",
            "src/domains/worldgen/regional_settings.h",
            "src/scripting/lua_platform/lua_platform_content.h",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "city": {
        "target": "content.gameplay",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/worldgen/city.cpp",
            "src/domains/worldgen/city.h",
            "src/scripting/lua_platform/lua_platform_content.h",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "faction_mission": {
        "target": "content.missions",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/npc/faction_mission.cpp",
            "src/domains/camp/faction_camp.h",
            "src/scripting/lua_platform/lua_platform_content.h",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "region_settings_city": {
        "target": "content.gameplay",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/worldgen/regional_settings.cpp",
            "src/domains/worldgen/regional_settings.h",
            "src/scripting/lua_platform/lua_platform_content.h",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "forest_biome_mapgen": {
        "target": "content.map",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/worldgen/regional_settings.cpp",
            "src/domains/worldgen/regional_settings.h",
            "src/scripting/lua_platform/lua_platform_content.h",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "MOD_INFO": {
        "target": "platform.mod-metadata",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_loader.cpp",
            "src/domains/systems/mod_manager.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "ITEM": {
        "target": "content.items",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "effect_on_condition": {
        "target": "platform.runtime-events-and-functions",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "tools/test_migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "MIGRATION": {
        "target": "content.gameplay",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "tools/test_migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "TRAIT_MIGRATION": {
        "target": "content.mutations",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "tools/test_migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "spell_migration": {
        "target": "content.magic",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "tools/test_migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "camp_migration": {
        "target": "content.camps",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "tools/test_migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "mod_migration": {
        "target": "content.gameplay",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "tools/test_migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
}

# These selectors still lack native content registrars.  Their entries remain
# useful as an explicit implementation queue, but are not shipped capability.
PLANNED_JSON = {
    "jmath_function": {
        "target": "content.state-and-values",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "tools/test_migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "widget": {
        "target": "content.gameplay",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "tools/test_migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "ter_furn_transform": {
        "target": "content.gameplay",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "tools/test_migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "profession_item_substitutions": {
        "target": "content.items",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "tools/test_migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "relic_procgen_data": {
        "target": "content.gameplay",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "tools/test_migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "city_building": {
        "target": "content.gameplay",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "tools/test_migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "pp_generator": {
        "target": "content.gameplay",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "tools/test_migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "enchantment": {
        "target": "content.gameplay",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "tools/test_migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "SPELL": {
        "target": "content.magic",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "tools/test_migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "bionic": {
        "target": "content.bionics",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "tools/test_migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "faction": {
        "target": "content.factions",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "tools/test_migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "mission_definition": {
        "target": "content.missions",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "tools/test_migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "mutation": {
        "target": "content.mutations",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "tools/test_migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "npc": {
        "target": "content.characters",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "tools/test_migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "npc_class": {
        "target": "content.characters",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "tools/test_migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "overmap_special": {
        "target": "content.map",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "tools/test_migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "overmap_terrain": {
        "target": "content.map",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "tools/test_migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "profession": {
        "target": "content.gameplay",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "tools/test_migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "vehicle": {
        "target": "content.vehicles",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "tools/test_migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "vehicle_part": {
        "target": "content.vehicles",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "tools/test_migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "vehicle_placement": {
        "target": "content.vehicles",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "tools/test_migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "vehicle_spawn": {
        "target": "content.vehicles",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "tools/test_migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
}

BOUNDED_IMPLEMENTED_JSON.update({
    "recipe": {
        "target": "content.recipes",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "practice": {
        "target": "content.recipes",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/crafting/recipe_dictionary.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "uncraft": {
        "target": "content.recipes",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/crafting/recipe_dictionary.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "tool_quality": {
        "target": "content.tool-qualities",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/crafting/requirements.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "technique": {
        "target": "content.martial-arts",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/character/martialarts.cpp",
            "src/scripting/lua_platform/lua_platform_content.h",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "martial_art": {
        "target": "content.martial-arts",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/character/martialarts.cpp",
            "src/scripting/lua_platform/lua_platform_content.h",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "trap": {
        "target": "content.map",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/map/trap.cpp",
            "src/domains/map/trap.h",
            "src/scripting/lua_platform/lua_platform_content.h",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "construction": {
        "target": "content.map",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/construction.cpp",
            "src/domains/crafting/construction.h",
            "src/scripting/lua_platform/lua_platform_content.h",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "furniture": {
        "target": "content.map",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/map/mapdata.cpp",
            "src/domains/map/mapdata.h",
            "src/scripting/lua_platform/lua_platform_content.h",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "terrain": {
        "target": "content.map",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/map/mapdata.cpp",
            "src/domains/map/mapdata.h",
            "src/scripting/lua_platform/lua_platform_content.h",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "fault": {
        "target": "content.faults",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/items/fault.cpp",
            "src/domains/items/fault.h",
            "src/scripting/lua_platform/lua_platform_content.h",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "fault_fix": {
        "target": "content.gameplay",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/items/fault.cpp",
            "src/domains/items/fault.h",
            "src/scripting/lua_platform/lua_platform_content.h",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "achievement": {
        "target": "content.gameplay",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/systems/achievement.cpp",
            "src/domains/systems/achievement.h",
            "src/scripting/lua_platform/lua_platform_content.h",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "conduct": {
        "target": "content.gameplay",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/systems/achievement.cpp",
            "src/domains/systems/achievement.h",
            "src/scripting/lua_platform/lua_platform_content.h",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "map_extra": {
        "target": "content.map",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/map/map_extras.cpp",
            "src/domains/map/map_extras.h",
            "src/scripting/lua_platform/lua_platform_content.h",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "weather_generator": {
        "target": "content.time-weather",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/worldgen/weather_gen.cpp",
            "src/domains/worldgen/weather_gen.h",
            "src/scripting/lua_platform/lua_platform_content.h",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "vitamin": {
        "target": "content.vitamins",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/character/vitamin.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "json_flag": {
        "target": "content.flags",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/items/flag.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "damage_type": {
        "target": "content.damage-types",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/combat/damage.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "material": {
        "target": "content.materials",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/items/material.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "ITEM_CATEGORY": {
        "target": "content.item-categories",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/items/item_category.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "proficiency": {
        "target": "content.proficiencies",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/character/proficiency.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "requirement": {
        "target": "content.requirements",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/crafting/requirements.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "recipe_group": {
        "target": "content.recipe-groups",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/crafting/recipe_groups.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "harvest": {
        "target": "content.harvest-lists",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/items/harvest.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "behavior": {
        "target": "content.behavior-trees",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/creatures/behavior.cpp",
            "src/domains/creatures/behavior_oracle.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "monster_attack": {
        "target": "content.monster-attacks",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/creatures/monstergenerator.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "effect_type": {
        "target": "content.effect-types",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/character/effect.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "weakpoint_set": {
        "target": "content.weakpoint-sets",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/combat/weakpoint.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "field_type": {
        "target": "content.field-types",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/map/field_type.cpp",
            "src/domains/map/map_field.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "item_group": {
        "target": "content.item-groups",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/items/item_factory.cpp",
            "src/domains/items/item_group.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "body_part": {
        "target": "content.body-parts",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/character/bodypart.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "body_graph": {
        "target": "content.body-graphs",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/legacy_frontends/menus/bodygraph.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "MONSTER": {
        "target": "content.monsters",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/creatures/monstergenerator.cpp",
            "src/domains/creatures/mtype.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "morale_type": {
        "target": "content.morale-types",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/character/morale_types.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "MONSTER_FACTION": {
        "target": "content.monster-factions",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/creatures/monfaction.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "mutation_type": {
        "target": "content.mutation-types",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/character/mutation_type.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "mood_face": {
        "target": "content.mood-faces",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/character/mood_face.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "ascii_art": {
        "target": "content.ascii-art",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/worldgen/ascii_art.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "clothing_mod": {
        "target": "content.clothing-modifications",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/crafting/clothing_mod.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "overmap_location": {
        "target": "content.overmap-locations",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/worldgen/overmap_location.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "map_extra_collection": {
        "target": "content.map-extra-collections",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/worldgen/regional_settings.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "explosion_light": {
        "target": "content.explosion-lights",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/combat/explosion_light.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "ammo_effect": {
        "target": "content.ammunition-effects",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/items/ammo_effect.cpp",
            "src/domains/combat/projectile.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "addiction_type": {
        "target": "content.addiction-types",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/character/addiction.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "character_mod": {
        "target": "content.character-modifiers",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/character/character_modifier.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "start_location": {
        "target": "content.start-locations",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/worldgen/start_location.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "climbing_aid": {
        "target": "content.climbing-aids",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/movement/climbing.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "weather_type": {
        "target": "content.weather-types",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/worldgen/weather_type.cpp",
            "src/domains/worldgen/weather_gen.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "score": {
        "target": "content.scores",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/systems/event_statistics.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "LOOT_ZONE": {
        "target": "content.zone-types",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/map/clzones.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "end_screen": {
        "target": "content.end-screens",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/legacy_frontends/menus/end_screen.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "snippet": {
        "target": "content.snippet-categories",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/systems/text_snippets.cpp",
            "src/domains/items/item_info.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "nested_category": {
        "target": "content.nested-recipe-categories",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/crafting/recipe.cpp",
            "src/domains/crafting/recipe_dictionary.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "movement_mode": {
        "target": "content.movement-modes",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/movement/move_mode.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "scenario": {
        "target": "content.scenarios",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/systems/scenario.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "monstergroup": {
        "target": "content.monster-groups",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/creatures/mongroup.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "wound": {
        "target": "content.wounds",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/character/wound.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "tools/test_migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "wound_fix": {
        "target": "content.wound-fixes",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/character/wound.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "tools/test_migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
})

# These legacy families are represented by bounded Platform service renderers
# rather than JSON-shaped content constructors.  The migration path is
# intentionally partial for coordinate side effects, dynamic dialogue, and
# unsupported legacy fields; those shapes remain explicit TODOs in reports.
BOUNDED_IMPLEMENTED_JSON.update({
    "mapgen": {
        "target": "services.mapgen.define",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/scripting/lua_platform/lua_platform_mapgen.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "tools/test_migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "mod_tileset": {
        "target": "services.tileset.register",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/domains/worldgen/mod_tileset.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "tools/test_migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "palette": {
        "target": "services.mapgen.register_palette",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "src/scripting/lua_platform/lua_platform_mapgen.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "tools/test_migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
    "talk_topic": {
        "target": "ccb.dialogue.register_topic",
        "evidence": [
            "src/scripting/lua_platform/lua_platform_runtime.cpp",
            "data/lua/types/ccb_platform_v1.d.lua",
            "tests/lua_platform_test.cpp",
            "tools/migrate_lua_first.py",
            "tools/test_migrate_lua_first.py",
            "data/lua/LUA_FIRST_PLATFORM.md",
        ],
    },
})

NATIVE_PRIMITIVE_DOMAINS = {
    "items",
    "crafting",
    "map",
    "vehicles",
    "missions",
    "characters",
    "creatures",
    "camps",
    "time-weather",
    "magic",
    "bionics",
    "mutations",
    "skills",
    "audio",
    "factions",
    "state-and-values",
    "presentation",
}

NATIVE_PRIMITIVE_EVIDENCE = [
    "src/scripting/lua_platform/lua_platform_runtime.cpp",
    "src/scripting/lua_platform/lua_platform_handle.cpp",
    "data/lua/types/ccb_platform_v1.d.lua",
    "tests/lua_platform_test.cpp",
    "data/lua/LUA_FIRST_PLATFORM.md",
]

BOUNDED_IMPLEMENTED_EOC = {
    # Charge-aware inventory queries and worn/wielded flag predicates now
    # lower to typed inventory APIs for proven Character slots.  Dynamic flag
    # values are validated through services.types.id; unsupported provenance
    # and implicit dialogue-reason body parts remain explicit TODOs.
    ("eoc-conditions", "has_ammo"): "services.items",
    ("eoc-conditions", "is_rotten"): "services.items",
    ("eoc-conditions", "u_has_item"): "services.inventory",
    ("eoc-conditions", "npc_has_item"): "services.inventory",
    ("eoc-conditions", "u_has_items"): "services.items",
    ("eoc-conditions", "npc_has_items"): "services.items",
    ("eoc-conditions", "u_has_item_with_flag"): "services.items",
    ("eoc-conditions", "npc_has_item_with_flag"): "services.items",
    ("eoc-conditions", "u_has_item_category"): "services.items",
    ("eoc-conditions", "npc_has_item_category"): "services.items",
    ("eoc-conditions", "u_has_software"): "services.characters",
    ("eoc-conditions", "npc_has_software"): "services.characters",
    ("eoc-conditions", "u_has_worn_with_flag"): "services.inventory",
    ("eoc-conditions", "npc_has_worn_with_flag"): "services.inventory",
    ("eoc-conditions", "u_has_wielded_with_flag"): "services.inventory",
    ("eoc-conditions", "npc_has_wielded_with_flag"): "services.inventory",
    ("eoc-conditions", "u_has_wielded_with_weapon_category"): (
        "services.items"
    ),
    ("eoc-conditions", "npc_has_wielded_with_weapon_category"): (
        "services.items"
    ),
    ("eoc-conditions", "u_has_wielded_with_skill"): "services.items",
    ("eoc-conditions", "npc_has_wielded_with_skill"): "services.items",
    ("eoc-conditions", "u_has_wielded_with_ammotype"): "services.items",
    ("eoc-conditions", "npc_has_wielded_with_ammotype"): "services.items",
    ("eoc-conditions", "npc_see_u"): "services.characters",
    ("eoc-conditions", "u_see_npc"): "services.characters",
    ("eoc-conditions", "npc_see_u_loc"): "services.creatures.perception",
    ("eoc-conditions", "u_see_npc_loc"): "services.creatures.perception",
    ("eoc-conditions", "u_monsters_in_direction"):
        "services.creatures.perception",
    ("eoc-conditions", "npc_has_visible_trait"): "services.characters",
    ("eoc-conditions", "u_has_visible_trait"): "services.characters",
    ("eoc-conditions", "npc_allies"): "services.characters",
    ("eoc-conditions", "npc_allies_global"): "services.characters",
    ("eoc-conditions", "npc_role_nearby"): "services.characters",
    ("eoc-conditions", "npc_near_om_location"): "services.map",
    ("eoc-conditions", "u_near_om_location"): "services.map",
    ("eoc-conditions", "at_safe_space"): (
        "services.overmap-safety-and-characters"
    ),
    ("eoc-effects", "npc_add_wet"): "services.wetness",
    ("eoc-effects", "npc_add_wound"): "services.wounds",
    ("eoc-effects", "npc_remove_wound"): "services.wounds",
    ("eoc-effects", "u_add_wound"): "services.wounds",
    ("eoc-effects", "u_remove_wound"): "services.wounds",
    ("eoc-effects", "npc_cancel_activity"): "services.activities",
    ("eoc-effects", "u_add_faction_trust"): "services.characters",
    ("eoc-effects", "npc_set_fac_relation"): "services.characters",
    ("eoc-effects", "u_set_fac_relation"): "services.characters",
    ("eoc-effects", "lightning"): "services.weather",
    ("eoc-effects", "next_weather"): "services.weather",
    ("eoc-effects", "sample_range"): "services.random",
    ("eoc-effects", "npc_set_fault"): "services.items",
    ("eoc-effects", "npc_set_random_fault_of_type"): "services.items",
    ("eoc-effects", "u_set_fault"): "services.items",
    ("eoc-effects", "u_set_random_fault_of_type"): "services.items",
    ("eoc-effects", "u_pick_bodypart"): "services.characters",
    ("eoc-effects", "npc_pick_bodypart"): "services.characters",
    ("eoc-effects", "u_travel_to_dimension"): "services.relocation",
    ("eoc-effects", "u_activate"): "services.items",
    ("eoc-effects", "npc_activate"): "services.items",
    ("eoc-effects", "custom_light_level"): (
        'services.weather.append_light_event'
    ),
    ("eoc-effects", "alter_timed_events"): "services.time",
    ("eoc-effects", "dimension_name"): "services.gameplay.environment",
    ("eoc-effects", "mirror_coordinates"): "services.coords",
    ("eoc-effects", "closest_city"): "services.overmap",
    ("eoc-conditions", "npc_is_travelling"): "services.character-navigation",
    ("eoc-conditions", "has_pickup_list"): "services.npcs.ai-rules",
    ("eoc-conditions", "player_see_npc"): "services.creatures.perception",

    ("eoc-conditions", "compare_string"): "services.gameplay.strings",
    ("eoc-conditions", "compare_string_match_all"): (
        "services.gameplay.strings"
    ),
    ("eoc-conditions", "line_of_sight"): "services.gameplay.environment",
    ("eoc-conditions", "current_dimension"): "services.gameplay.environment",
    ("eoc-conditions", "expects_vars"): "services.lua-context",
    ("eoc-conditions", "math"): "native-lua-expression",
    ("eoc-conditions", "is_day"): "services.gameplay.environment",
    ("eoc-conditions", "is_season"): "services.time",
    ("eoc-conditions", "is_weather"): "services.weather",
    ("eoc-conditions", "map_furniture_with_flag"): (
        "services.gameplay.environment"
    ),
    ("eoc-conditions", "mod_is_loaded"): "services.gameplay.mods",
    ("eoc-conditions", "one_in_chance"): "services.random",
    ("eoc-conditions", "roll_contested"): "services.random",
    ("eoc-conditions", "u_has_bionics"): "services.bionics",
    ("eoc-conditions", "u_has_activity"): "services.activities",
    ("eoc-conditions", "u_can_drop_weapon"): (
        "services.inventory-and-martial-arts"
    ),
    ("eoc-conditions", "u_is_wearing"): "services.inventory",
    ("eoc-conditions", "u_has_move_mode"): "services.characters.movement",
    ("eoc-conditions", "u_has_weapon"): "services.inventory-and-martial-arts",
    ("eoc-conditions", "u_has_any_trait"): "services.mutations",
    ("eoc-conditions", "u_has_martial_art"): "services.martial_arts",
    ("eoc-conditions", "u_has_proficiency"): "services.proficiencies",
    ("eoc-conditions", "u_has_profession"): "services.characters",
    ("eoc-conditions", "u_has_trait"): "services.mutations",
    ("eoc-conditions", "u_know_recipe"): "services.recipes",
    ("eoc-conditions", "u_using_martial_art"): "services.martial_arts",
    ("eoc-conditions", "npc_has_trait"): "services.mutations",
    ("eoc-conditions", "npc_has_any_trait"): "services.mutations",
    ("eoc-conditions", "npc_has_martial_art"): "services.martial_arts",
    ("eoc-conditions", "npc_using_martial_art"): "services.martial_arts",
    ("eoc-conditions", "npc_has_proficiency"): "services.proficiencies",
    ("eoc-conditions", "npc_has_bionics"): "services.bionics",
    ("eoc-conditions", "x_in_y_chance"): "services.random",
    ("eoc-conditions", "player_see_u"): "services.creatures.perception",
    ("eoc-conditions", "u_at_safe_space"): (
        "services.overmap-safety-and-characters"
    ),
    ("eoc-conditions", "npc_at_safe_space"): (
        "services.overmap-safety-and-characters"
    ),
    ("eoc-conditions", "u_has_pickup_list"): "services.npcs.ai-rules",
    ("eoc-conditions", "u_is_travelling"): "services.character-navigation",
    ("eoc-conditions", "u_has_strength"): "services.characters",
    ("eoc-conditions", "npc_has_strength"): "services.characters",
    ("eoc-conditions", "u_has_dexterity"): "services.characters",
    ("eoc-conditions", "npc_has_dexterity"): "services.characters",
    ("eoc-conditions", "u_has_intelligence"): "services.characters",
    ("eoc-conditions", "npc_has_intelligence"): "services.characters",
    ("eoc-conditions", "u_has_perception"): "services.characters",
    ("eoc-conditions", "npc_has_perception"): "services.characters",
    ("eoc-conditions", "u_is_warm"): "services.characters",
    ("eoc-conditions", "npc_is_warm"): "services.characters",
    ("eoc-conditions", "u_is_deaf"): "services.characters",
    ("eoc-conditions", "npc_is_deaf"): "services.characters",
    ("eoc-conditions", "u_is_alive"): "services.characters",
    ("eoc-conditions", "npc_is_alive"): "services.characters",
    ("eoc-conditions", "u_is_underwater"): "services.characters",
    ("eoc-conditions", "npc_is_underwater"): "services.characters",
    ("eoc-conditions", "u_has_part_temp"): "services.characters",
    ("eoc-conditions", "npc_has_part_temp"): "services.characters",
    ("eoc-conditions", "u_is_avatar"): "services.characters",
    ("eoc-conditions", "u_female"): "services.characters",
    ("eoc-conditions", "u_has_cash"): "services.characters",
    ("eoc-conditions", "u_has_flag"): "services.characters",
    ("eoc-conditions", "u_has_camp"): "services.camps",
    ("eoc-conditions", "u_has_mission"): "services.missions",
    ("eoc-conditions", "map_terrain_id"): "services.gameplay.environment",
    ("eoc-conditions", "map_furniture_id"): "services.gameplay.environment",
    ("eoc-conditions", "map_field_id"): "services.gameplay.environment",
    ("eoc-conditions", "map_terrain_with_flag"): (
        "services.gameplay.environment"
    ),
    ("eoc-conditions", "map_in_city"): "services.overmap",
    ("eoc-conditions", "map_is_outside"): "services.gameplay.environment",
    ("eoc-conditions", "u_is_on_terrain"): "services.gameplay.environment",
    ("eoc-conditions", "npc_is_on_terrain"): "services.gameplay.environment",
    ("eoc-conditions", "u_is_on_furniture"): "services.gameplay.environment",
    ("eoc-conditions", "npc_is_on_furniture"): "services.gameplay.environment",
    ("eoc-conditions", "u_is_in_field"): "services.gameplay.environment",
    ("eoc-conditions", "npc_is_in_field"): "services.gameplay.environment",
    ("eoc-conditions", "u_is_on_terrain_with_flag"): (
        "services.gameplay.environment"
    ),
    ("eoc-conditions", "npc_is_on_terrain_with_flag"): (
        "services.gameplay.environment"
    ),
    ("eoc-conditions", "u_is_on_furniture_with_flag"): (
        "services.gameplay.environment"
    ),
    ("eoc-conditions", "npc_is_on_furniture_with_flag"): (
        "services.gameplay.environment"
    ),
    ("eoc-conditions", "u_is_falling"): "services.characters",
    ("eoc-conditions", "npc_is_falling"): "services.characters",
    ("eoc-conditions", "u_is_floating"): "services.characters",
    ("eoc-conditions", "npc_is_floating"): "services.characters",
    ("eoc-conditions", "u_is_flying"): "services.characters",
    ("eoc-conditions", "npc_is_flying"): "services.characters",
    ("eoc-conditions", "u_is_sinking"): "services.characters",
    ("eoc-conditions", "npc_is_sinking"): "services.characters",
    ("eoc-conditions", "u_is_skidding"): "services.characters",
    ("eoc-conditions", "npc_is_skidding"): "services.characters",
    ("eoc-conditions", "u_need"): "services.characters",
    ("eoc-conditions", "npc_need"): "services.characters",
    ("eoc-conditions", "u_mission_complete"): "services.missions",
    ("eoc-conditions", "u_mission_failed"): "services.missions",
    ("eoc-conditions", "u_mission_goal"): "services.missions",
    ("eoc-conditions", "u_mission_incomplete"): "services.missions",
    ("eoc-conditions", "u_has_available_mission"): "services.missions",
    ("eoc-conditions", "u_has_many_available_missions"): "services.missions",
    ("eoc-conditions", "u_has_no_available_mission"): "services.missions",
    ("eoc-conditions", "u_aim_rule"): "services.characters",
    ("eoc-conditions", "u_engagement_rule"): "services.characters",
    ("eoc-conditions", "u_cbm_recharge_rule"): "services.characters",
    ("eoc-conditions", "u_cbm_reserve_rule"): "services.characters",
    ("eoc-conditions", "u_bodytype"): "services.characters",
    ("eoc-conditions", "npc_bodytype"): "services.characters",
    ("eoc-conditions", "u_can_float"): "services.characters",
    ("eoc-conditions", "npc_can_float"): "services.characters",
    ("eoc-conditions", "u_can_fly"): "services.characters",
    ("eoc-conditions", "npc_can_fly"): "services.characters",
    ("eoc-conditions", "u_following"): "services.characters",
    ("eoc-conditions", "u_is_trait_purifiable"): "services.mutations",
    ("eoc-conditions", "npc_is_trait_purifiable"): "services.mutations",
    ("eoc-conditions", "u_available"): "services.characters",
    ("eoc-conditions", "u_rule"): "services.characters",
    ("eoc-conditions", "u_safe_mode_trigger"): "services.gameplay.environment",
    ("eoc-conditions", "u_has_part_flag"): "services.characters",
    ("eoc-conditions", "npc_has_part_flag"): "services.characters",
    ("eoc-conditions", "u_has_class"): "services.characters",
    ("eoc-conditions", "npc_has_profession"): "services.characters",
    ("eoc-conditions", "npc_has_flag"): "services.characters",
    ("eoc-conditions", "npc_is_wearing"): "services.inventory",
    ("eoc-conditions", "npc_has_pickup_list"): "services.npcs.ai-rules",
    ("eoc-conditions", "npc_has_class"): "services.characters",
    ("eoc-conditions", "u_is_outside"): "services.gameplay.environment",
    ("eoc-conditions", "npc_is_outside"): "services.gameplay.environment",
    ("eoc-conditions", "u_male"): "services.characters",
    ("eoc-conditions", "npc_male"): "services.characters",
    ("eoc-conditions", "npc_female"): "services.characters",
    ("eoc-conditions", "u_is_character"): "services.characters",
    ("eoc-conditions", "npc_is_character"): "services.characters",
    ("eoc-conditions", "npc_is_npc"): "services.characters",
    ("eoc-conditions", "npc_aim_rule"): "services.npcs",
    ("eoc-conditions", "npc_engagement_rule"): "services.npcs",
    ("eoc-conditions", "npc_cbm_reserve_rule"): "services.npcs",
    ("eoc-conditions", "npc_cbm_recharge_rule"): "services.npcs",
    ("eoc-conditions", "u_is_npc"): "services.characters",
    ("eoc-conditions", "npc_is_avatar"): "services.characters",
    ("eoc-conditions", "u_is_monster"): "services.characters",
    ("eoc-conditions", "npc_is_monster"): "services.characters",
    ("eoc-conditions", "u_is_item"): "services.characters",
    ("eoc-conditions", "npc_is_item"): "services.characters",
    ("eoc-conditions", "u_is_furniture"): "services.characters",
    ("eoc-conditions", "npc_is_furniture"): "services.characters",
    ("eoc-conditions", "u_is_vehicle"): "services.characters",
    ("eoc-conditions", "npc_is_vehicle"): "services.characters",
    ("eoc-conditions", "u_exists"): "services.characters",
    ("eoc-conditions", "npc_exists"): "services.characters",
    ("eoc-conditions", "npc_hostile"): "services.npcs",
    ("eoc-conditions", "npc_friend"): "services.npcs",
    ("eoc-conditions", "u_hostile"): "services.characters",
    ("eoc-conditions", "u_friend"): "services.npcs",
    ("eoc-conditions", "u_is_in_vehicle"): "services.characters",
    ("eoc-conditions", "u_controlling_vehicle"): "services.characters",
    ("eoc-conditions", "u_driving"): "services.characters",
    ("eoc-conditions", "u_is_riding"): "services.characters",
    ("eoc-conditions", "u_is_avatar_passenger"): "services.characters",
    ("eoc-conditions", "u_is_driven"): "services.characters",
    ("eoc-conditions", "u_is_remote_controlled"): "services.characters",
    ("eoc-conditions", "u_is_on_rails"): "services.characters",
    ("eoc-conditions", "npc_is_in_vehicle"): "services.characters",
    ("eoc-conditions", "npc_controlling_vehicle"): "services.characters",
    ("eoc-conditions", "npc_driving"): "services.characters",
    ("eoc-conditions", "npc_is_riding"): "services.characters",
    ("eoc-conditions", "npc_is_avatar_passenger"): "services.characters",
    ("eoc-conditions", "npc_is_driven"): "services.characters",
    ("eoc-conditions", "npc_is_remote_controlled"): "services.characters",
    ("eoc-conditions", "npc_is_on_rails"): "services.characters",
    ("eoc-conditions", "u_vehicle_owned_by_avatar"): "services.characters",
    ("eoc-conditions", "npc_vehicle_owned_by_avatar"): "services.characters",
    ("eoc-conditions", "npc_following"): "services.characters",
    ("eoc-conditions", "npc_available"): "services.characters",
    ("eoc-conditions", "npc_rule"): "services.npcs",
    ("eoc-conditions", "u_override"): "services.characters",
    ("eoc-conditions", "npc_override"): "services.npcs",
    ("eoc-conditions", "npc_has_assigned_camp"): "services.camps",
    ("eoc-conditions", "has_alpha"): "services.dialogue-projection",
    ("eoc-conditions", "has_beta"): "services.dialogue-projection",
    ("eoc-conditions", "is_by_radio"): "services.dialogue-projection",
    ("eoc-conditions", "has_reason"): "services.dialogue-projection",
    ("eoc-conditions", "follower_present"): "services.followers",
    ("eoc-conditions", "is_outside"): "services.gameplay.environment",
    ("eoc-conditions", "has_assigned_mission"): "services.missions",
    ("eoc-conditions", "has_many_assigned_missions"): "services.missions",
    ("eoc-conditions", "has_no_assigned_mission"): "services.missions",
    ("eoc-conditions", "has_available_mission"): "services.missions",
    ("eoc-conditions", "has_many_available_missions"): "services.missions",
    ("eoc-conditions", "has_no_available_mission"): "services.missions",
    ("eoc-conditions", "npc_has_available_mission"): "services.missions",
    ("eoc-conditions", "npc_has_many_available_missions"): "services.missions",
    ("eoc-conditions", "npc_has_no_available_mission"): "services.missions",
    ("eoc-conditions", "mission_complete"): "services.missions",
    ("eoc-conditions", "mission_incomplete"): "services.missions",
    ("eoc-conditions", "mission_failed"): "services.missions",
    ("eoc-conditions", "npc_mission_complete"): "services.missions",
    ("eoc-conditions", "npc_mission_incomplete"): "services.missions",
    ("eoc-conditions", "npc_mission_failed"): "services.missions",
    ("eoc-effects", "give_achievement"): "services.achievements",
    ("eoc-effects", "message"): "services.message",
    ("eoc-effects", "npc_set_flag"): "services.items",
    ("eoc-effects", "npc_unset_flag"): "services.items",
    ("eoc-effects", "u_add_bionic"): "services.bionics",
    ("eoc-effects", "npc_add_bionic"): "services.bionics",
    ("eoc-effects", "u_cancel_activity"): "services.activities",
    ("eoc-effects", "u_add_effect"): "services.effects",
    ("eoc-effects", "npc_add_effect"): "services.effects",
    ("eoc-effects", "u_add_wet"): "services.wetness",
    ("eoc-effects", "u_forget_martial_art"): "services.martial_arts",
    ("eoc-effects", "npc_forget_martial_art"): "services.martial_arts",
    ("eoc-effects", "u_forget_recipe"): "services.recipes",
    ("eoc-effects", "npc_forget_recipe"): "services.recipes",
    ("eoc-effects", "u_learn_martial_art"): "services.martial_arts",
    ("eoc-effects", "npc_learn_martial_art"): "services.martial_arts",
    ("eoc-effects", "u_learn_recipe"): "services.recipes",
    ("eoc-effects", "npc_learn_recipe"): "services.recipes",
    ("eoc-effects", "u_lose_bionic"): "services.bionics",
    ("eoc-effects", "npc_lose_bionic"): "services.bionics",
    ("eoc-effects", "u_lose_effect"): "services.effects",
    ("eoc-effects", "u_add_morale"): "services.morale",
    ("eoc-effects", "npc_add_morale"): "services.morale",
    ("eoc-effects", "u_lose_morale"): "services.morale",
    ("eoc-effects", "npc_lose_morale"): "services.morale",
    ("eoc-effects", "u_lose_var"): "services.variables",
    ("eoc-effects", "npc_lose_var"): "services.variables",
    ("eoc-effects", "u_message"): "services.message",
    ("eoc-effects", "npc_message"): "services.message",
    ("eoc-effects", "sound_effect"): "services.sound",
    ("eoc-effects", "u_wants_to_talk"): "services.characters",
    ("eoc-effects", "npc_wants_to_talk"): "services.npcs",
    ("eoc-effects", "hostile"): "services.npcs",
    ("eoc-effects", "flee"): "services.npcs",
    ("eoc-effects", "u_spawn_item"): "services.inventory",
    ("eoc-effects", "map_spawn_item"): "services.world",
    ("eoc-effects", "player_weapon_away"): "services.inventory",
    ("eoc-effects", "set_trap"): "services.world-and-coords",
    ("eoc-effects", "signal_hordes"): "services.hordes",
    ("eoc-effects", "reveal_route"): "services.overmap",
    ("eoc-effects", "follow"): "services.followers-and-npcs",
    ("eoc-effects", "stop_following"): "services.followers-and-npcs",
    ("eoc-effects", "stranger_neutral"): "services.npcs",
    ("eoc-effects", "end_conversation"): "services.dialogue",
    ("eoc-conditions", "u_can_see"): "services.creatures.perception",
    ("eoc-conditions", "npc_can_see"): "services.creatures.perception",
    ("eoc-conditions", "u_has_species"): "services.characters",
    ("eoc-conditions", "npc_has_species"): "services.characters",
    ("eoc-conditions", "u_has_stolen_item"): "services.inventory",
    ("eoc-conditions", "u_can_stow_weapon"): "services.inventory",
    ("eoc-conditions", "u_are_owed"): "services.npcs",
    ("eoc-conditions", "u_train_skills"): "services.skills",
    ("eoc-conditions", "u_train_spells"): "services.magic",
    ("eoc-conditions", "u_train_styles"): "services.martial_arts",
    ("eoc-effects", "turn_cost"): "services.characters-and-time",
    ("eoc-effects", "wake_up"): "services.npcs",
    ("eoc-effects", "reveal_stats"): "services.npcs",
    ("eoc-conditions", "npc_train_skills"): "services.skills",
    ("eoc-conditions", "npc_train_spells"): "services.magic",
    ("eoc-conditions", "npc_train_styles"): "services.martial_arts",
    ("eoc-conditions", "npc_has_stolen_item"): "services.inventory",
    ("eoc-conditions", "npc_can_stow_weapon"): "services.inventory",
    ("eoc-effects", "insult_combat"): "services.npcs",
    ("eoc-effects", "lead_to_safety"): "services.npcs",
    ("eoc-effects", "leave"): "services.npcs",
    ("eoc-effects", "follow_only"): "services.followers-and-npcs",
    ("eoc-effects", "deny_follow"): "services.effects",
    ("eoc-effects", "deny_lead"): "services.effects",
    ("eoc-effects", "deny_equipment"): "services.effects",
    ("eoc-effects", "deny_train"): "services.effects",
    ("eoc-effects", "deny_personal_info"): "services.effects",
    ("eoc-effects", "player_leaving"): "services.npcs",
    ("eoc-effects", "start_mugging"): "services.npcs",
    ("eoc-effects", "remove_stolen_status"): "services.npcs",
    ("eoc-effects", "assign_guard"): "services.npcs",
    ("eoc-effects", "stop_guard"): "services.npcs",
    ("eoc-effects", "buy_chicken"): "services.spawns",
    ("eoc-effects", "buy_horse"): "services.spawns",
    ("eoc-effects", "buy_cow"): "services.spawns",
    ("eoc-effects", "start_trade"): "services.dialogue",
    ("eoc-effects", "barber_hair"): "services.dialogue",
    ("eoc-effects", "barber_beard"): "services.dialogue",
    ("eoc-effects", "buy_haircut"): "services.dialogue",
    ("eoc-effects", "buy_shave"): "services.dialogue",
    ("eoc-effects", "revert_activity"): "services.activities",
    ("eoc-effects", "morale_chat_activity"): "services.activities",
    ("eoc-effects", "do_butcher"): "services.activities",
    ("eoc-effects", "do_chop_plank"): "services.activities",
    ("eoc-effects", "do_chop_trees"): "services.activities",
    ("eoc-effects", "do_construction"): "services.activities",
    ("eoc-effects", "do_farming"): "services.activities",
    ("eoc-effects", "do_fishing"): "services.activities",
    ("eoc-effects", "do_mining"): "services.activities",
    ("eoc-effects", "do_mopping"): "services.activities",
    ("eoc-effects", "do_read"): "services.activities",
    ("eoc-effects", "do_eread"): "services.activities",
    ("eoc-effects", "do_read_repeatedly"): "services.activities",
    ("eoc-effects", "do_study"): "services.activities",
    ("eoc-effects", "sort_loot"): "services.activities",
    ("eoc-effects", "do_craft"): "services.activities",
    ("eoc-effects", "do_disassembly"): "services.activities",
    ("eoc-effects", "do_vehicle_deconstruct"): "services.activities",
    ("eoc-effects", "do_vehicle_repair"): "services.activities",
    ("eoc-effects", "drop_items_in_place"): "services.activities",
    ("eoc-effects", "find_mount"): "services.activities",
    ("eoc-effects", "start_training"): "services.activities",
    ("eoc-effects", "start_training_seminar"): "services.activities",
    ("eoc-effects", "distribute_food_auto"): "services.activities",
    ("eoc-effects", "dismount"): "services.dialogue",
    ("eoc-effects", "lesser_give_aid"): "services.dialogue",
    ("eoc-effects", "give_all_aid"): "services.dialogue",
    ("eoc-effects", "lesser_give_all_aid"): "services.dialogue",
    ("eoc-effects", "open_dialogue"): "services.dialogue",
    ("eoc-effects", "pick_style"): "services.dialogue",
    ("eoc-effects", "take_control"): "services.dialogue",
    ("eoc-effects", "u_teleport"): "services.relocation",
    ("eoc-effects", "npc_teleport"): "services.relocation",
    ("eoc-effects", "u_set_goal"): "services.npcs",
    ("eoc-effects", "npc_set_goal"): "services.npcs",
    ("eoc-effects", "u_set_guard_pos"): "services.npcs",
    ("eoc-effects", "npc_set_guard_pos"): "services.npcs",
    ("eoc-effects", "goto_location"): "services.npcs",
    ("eoc-effects", "u_deal_damage"): "services.characters",
    ("eoc-effects", "npc_deal_damage"): "services.characters",
    ("eoc-effects", "trigger_event"): "services.gameplay",
    ("eoc-effects", "set_browsed"): "services.items",
    ("eoc-effects", "transform_item"): "services.items",
    ("eoc-effects", "clear_dimension"): "services.dialogue",
    ("eoc-effects", "clear_overrides"): "services.dialogue",
    ("eoc-effects", "place_override"): "services.world",
    ("eoc-effects", "transform_line"): "services.world",
    ("eoc-effects", "u_assign_activity"): "services.activities",
    ("eoc-effects", "npc_assign_activity"): "services.activities",
    ("eoc-conditions", "npc_has_activity"): "services.activities",
    ("eoc-conditions", "u_query"): "services.presentation",
    # Native NPC service surfaces retain the legacy interactive workflow while
    # keeping the migrated handler on the typed Platform contract.
    ("eoc-effects", "npc_rules_menu"): "services.npcs",
    ("eoc-effects", "set_npc_pickup"): "services.npcs",
    ("eoc-effects", "start_training_npc"): "services.npcs",
    # These selectors are bounded only where the migrator can prove a typed
    # actor variable and a finite literal.  The target is the real variable
    # service; unsupported legacy shapes remain explicit TODOs.
    ("eoc-effects", "math"): "services.variables",
    ("eoc-effects", "copy_var"): "services.variables",
    ("eoc-effects", "set_string_var"): "services.variables",
    ("eoc-effects", "take_control_menu"): "services.presentation",
    ("eoc-effects", "add_mission"): "services.missions",
    ("eoc-effects", "basecamp_mission"): "services.missions",
    ("eoc-effects", "clear_mission"): "services.missions",
    ("eoc-effects", "companion_mission"): "services.missions",
    ("eoc-effects", "finish_mission"): "services.missions",
    ("eoc-effects", "mission_failure"): "services.missions",
    ("eoc-effects", "assign_mission"): "services.missions-and-dialogue",
    ("eoc-conditions", "mission_goal"): "services.missions",
    ("eoc-conditions", "mission_has_generic_rewards"): "services.missions",
    ("eoc-conditions", "npc_mission_goal"): "services.missions",
    ("eoc-effects", "abandon_camp"): "services.camps",
    ("eoc-effects", "assign_camp"): "services.camps",
    ("eoc-effects", "return_to_camp_duties"): "services.camps",
    ("eoc-effects", "start_camp"): "services.camps",
    ("eoc-effects", "bionic_install"): "services.bionics",
    ("eoc-effects", "bionic_install_allies"): "services.bionics",
    ("eoc-effects", "bionic_remove"): "services.bionics",
    ("eoc-effects", "bionic_remove_allies"): "services.bionics",
    ("eoc-effects", "repair_bionic_limbs"): "services.bionics",
    ("eoc-effects", "quote_vehicle_full_repair"): "services.vehicles",
    ("eoc-effects", "select_vehicle_part_service"): "services.vehicles",
    ("eoc-effects", "start_vehicle_full_repair"): "services.vehicles",
    ("eoc-effects", "npc_run_vehicle_eocs"): "services.vehicles",
    ("eoc-effects", "u_run_vehicle_eocs"): "services.vehicles",
    ("eoc-effects", "copy_location"): "services.world",
    ("eoc-effects", (
        'location_variable_adjust'
    )): (
        'services.coords-and-variables'
    ),
    ("eoc-effects", "mapgen_update"): "services.map",
    ("eoc-effects", "npc_location_variable"): "services.map",
    ("eoc-effects", "npc_map_run_eocs"): "services.map",
    ("eoc-effects", "npc_set_field"): "services.map",
    ("eoc-conditions", "npc_at_om_location"): "services.map",
    ("eoc-conditions", "npc_can_see_location"): "services.map",
    ("eoc-conditions", "overmap_at_point"): "services.map",
    ("eoc-conditions", "u_at_om_location"): "services.map",
    ("eoc-conditions", "u_can_see_location"): "services.map",
    ("eoc-conditions", "npc_can_drop_weapon"): (
        "services.inventory-and-martial-arts"
    ),
    ("eoc-conditions", "npc_has_items_sum"): "services.inventory",
    ("eoc-conditions", "npc_has_weapon"): (
        "services.inventory-and-martial-arts"
    ),
    ("eoc-conditions", "u_has_items_sum"): "services.inventory",
    ("eoc-effects", "drop_stolen_item"): "services.items",
    ("eoc-effects", "drop_weapon"): "services.items",
    ("eoc-effects", "give_equipment"): "services.inventory-and-presentation",
    ("eoc-effects", "mission_reward"): "services.missions",
    ("eoc-effects", "mission_success"): "services.missions",
    ("eoc-effects", "npc_consume_item"): "services.items",
    ("eoc-effects", "npc_consume_item_sum"): "services.items",
    ("eoc-effects", "npc_gets_item"): "services.items",
    ("eoc-effects", "npc_gets_item_to_use"): "services.items",
    ("eoc-effects", "npc_map_run_item_eocs"): "services.items",
    ("eoc-effects", "npc_pickup_items"): "services.items",
    ("eoc-effects", "npc_remove_item_with"): "services.items",
    ("eoc-effects", "offer_mission"): "services.missions",
    ("eoc-effects", "player_weapon_drop"): "services.items",
    ("eoc-effects", "quote_npc_trade_item"): "services.items",
    ("eoc-effects", "remove_active_mission"): "services.missions",
    ("eoc-effects", "reveal_map"): "services.map",
    ("eoc-effects", "revert_location"): "services.world",
    ("eoc-effects", "set_furniture"): "services.map",
    ("eoc-effects", "set_item_category_spawn_rates"): (
        "services.item_categories"
    ),
    ("eoc-effects", "set_terrain"): "services.map",
    ("eoc-effects", "u_buy_item"): "services.items",
    ("eoc-effects", "u_consume_item"): "services.items",
    ("eoc-effects", "u_consume_item_sum"): "services.items",
    ("eoc-effects", "u_location_variable"): "services.map",
    ("eoc-effects", "u_map_run_eocs"): "services.map",
    ("eoc-effects", "u_map_run_item_eocs"): "services.items",
    ("eoc-effects", "u_pickup_items"): "services.items",
    ("eoc-effects", "u_remove_item_with"): "services.items",
    ("eoc-effects", "u_sell_item"): "services.items",
    ("eoc-effects", "u_set_field"): "services.map",
    ("eoc-effects", "u_set_flag"): "services.items",
    ("eoc-effects", "u_unset_flag"): "services.items",
    ("eoc-conditions", "npc_has_any_effect"): "services.effects",
    ("eoc-conditions", "npc_has_effect"): "services.effects",
    ("eoc-conditions", "npc_has_move_mode"): "services.characters.movement",
    ("eoc-conditions", "npc_query"): "services.characters",
    ("eoc-conditions", "npc_service"): "services.characters",
    ("eoc-conditions", "u_has_any_effect"): "services.effects",
    ("eoc-conditions", "u_has_effect"): "services.effects",
    ("eoc-conditions", "u_has_faction_trust"): "services.factions",
    ("eoc-conditions", "u_service"): "services.characters",
    ("eoc-effects", "clear_npc_rule"): "services.characters",
    ("eoc-effects", "copy_npc_rules"): "services.npcs",
    ("eoc-effects", "give_aid"): "services.characters-and-effects",
    ("eoc-effects", "npc_add_var"): "services.variables",
    ("eoc-effects", "npc_attack"): "services.characters",
    ("eoc-effects", "npc_bulk_donate"): "services.characters",
    ("eoc-effects", "npc_bulk_trade_accept"): "services.characters",
    ("eoc-effects", "npc_cast_spell"): "services.characters",
    ("eoc-effects", "npc_choose_adjacent_highlight"): "services.targeting",
    ("eoc-effects", "npc_die"): "services.characters",
    ("eoc-effects", "npc_emit"): "services.characters",
    ("eoc-effects", "npc_explosion"): "services.characters",
    ("eoc-effects", "npc_change_class"): "services.npcs",
    ("eoc-effects", "npc_change_faction"): "services.npcs",
    ("eoc-effects", "npc_first_topic"): "services.characters",
    ("eoc-effects", "npc_knockback"): "services.characters",
    ("eoc-effects", "npc_level_spell_class"): "services.characters",
    ("eoc-effects", "npc_lose_category"): "services.mutations",
    ("eoc-effects", "npc_lose_mutation_type"):
        "services.mutations.remove_type",
    ("eoc-effects", "npc_lose_effect"): "services.effects",
    ("eoc-effects", "npc_make_radio_representative"): "services.npcs",
    ("eoc-effects", "npc_make_sound"): "services.sound",
    ("eoc-effects", "npc_mutate"): "services.characters",
    ("eoc-effects", "npc_mutate_category"): "services.characters",
    ("eoc-effects", "npc_mutate_towards"): "services.characters",
    ("eoc-effects", "npc_prevent_death"): "runtime.hooks.character-fatal",
    ("eoc-effects", "npc_query_omt"): "services.targeting",
    ("eoc-effects", "npc_query_tile"): "services.targeting",
    ("eoc-effects", "npc_ranged_attack"): "services.characters",
    ("eoc-effects", "npc_recalculate_enchantment_cache"): (
        "services.characters"
    ),
    ("eoc-effects", "npc_roll_remainder"): "services.characters",
    ("eoc-effects", "npc_run_fixed_zone_eocs"): "services.characters",
    ("eoc-effects", "npc_run_inv_eocs"): "services.characters",
    ("eoc-effects", "npc_run_monster_eocs"): "services.characters",
    ("eoc-effects", "npc_run_npc_eocs"): "services.characters",
    ("eoc-effects", "npc_set_talker"): "services.characters",
    ("eoc-effects", "npc_set_trait_purifiability"): "services.mutations",
    ("eoc-effects", "npc_spawn_monster"): "services.characters",
    ("eoc-effects", "npc_spawn_npc"): "services.characters",
    ("eoc-effects", "npc_thankful"): "services.npcs",
    ("eoc-effects", "npc_transform_radius"): "services.characters",
    ("eoc-effects", "set_npc_aim_rule"): "services.characters",
    ("eoc-effects", "set_npc_cbm_recharge_rule"): "services.characters",
    ("eoc-effects", "set_npc_cbm_reserve_rule"): "services.characters",
    ("eoc-effects", "set_npc_engagement_rule"): "services.characters",
    ("eoc-effects", "set_npc_rule"): "services.characters",
    ("eoc-effects", "toggle_npc_rule"): "services.characters",
    ("eoc-effects", "u_add_var"): "services.variables",
    ("eoc-effects", "u_attack"): "services.characters",
    ("eoc-effects", "u_bulk_donate"): "services.characters",
    ("eoc-effects", "u_bulk_trade_accept"): "services.characters",
    ("eoc-effects", "u_buy_monster"): "services.characters",
    ("eoc-effects", "u_cast_spell"): "services.characters",
    ("eoc-effects", "u_choose_adjacent_highlight"): "services.targeting",
    ("eoc-effects", "u_die"): "services.characters",
    ("eoc-effects", "u_emit"): "services.characters",
    ("eoc-effects", "u_explosion"): "services.characters",
    ("eoc-effects", "u_faction_rep"): "services.npcs",
    ("eoc-effects", "u_knockback"): "services.characters",
    ("eoc-effects", "u_level_spell_class"): "services.characters",
    ("eoc-effects", "u_lose_category"): "services.mutations",
    ("eoc-effects", "u_lose_mutation_type"): "services.mutations.remove_type",
    ("eoc-effects", "u_make_radio_representative"): "services.characters",
    ("eoc-effects", "u_make_sound"): "services.sound",
    ("eoc-effects", "u_mutate"): "services.characters",
    ("eoc-effects", "u_mutate_category"): "services.characters",
    ("eoc-effects", "u_mutate_towards"): "services.characters",
    ("eoc-effects", "u_prevent_death"): "runtime.hooks.character-fatal",
    ("eoc-effects", "u_query_omt"): "services.targeting",
    ("eoc-effects", "u_query_tile"): "services.targeting",
    ("eoc-effects", "u_ranged_attack"): "services.characters",
    ("eoc-effects", "u_recalculate_enchantment_cache"): "services.characters",
    ("eoc-effects", "u_roll_remainder"): "services.characters",
    ("eoc-effects", "u_run_fixed_zone_eocs"): "services.characters",
    ("eoc-effects", "u_run_inv_eocs"): "services.characters",
    ("eoc-effects", "u_run_monster_eocs"): "services.characters",
    ("eoc-effects", "u_run_npc_eocs"): "services.characters",
    ("eoc-effects", "u_set_talker"): "services.characters",
    ("eoc-effects", "u_set_trait_purifiability"): "services.mutations",
    ("eoc-effects", "u_spawn_monster"): "services.characters",
    ("eoc-effects", "u_spawn_npc"): "services.characters",
    ("eoc-effects", "u_spend_cash"): "services.characters",
    ("eoc-effects", "u_transform_radius"): "services.characters",
    ("eoc-effects", "add_debt"): "services.npcs",
}

BOUNDED_IMPLEMENTED_EOC_EVIDENCE = [
    "src/scripting/lua_platform/lua_platform_runtime.cpp",
    "data/lua/types/ccb_platform_v1.d.lua",
    "tests/lua_platform_test.cpp",
    "tools/migrate_lua_first.py",
    "tools/test_migrate_lua_first.py",
    "data/lua/LUA_FIRST_PLATFORM.md",
]

# These selectors were historically promoted when a domain name or a legacy
# implementation reference existed, even though the migrator still emits an
# explicit TODO for every shape.  Keeping them in the bounded bucket makes the
# ledger claim selector-level parity that the Lua contract does not provide.
# Retire them until a typed service, a bounded renderer, and focused evidence
# land together.  The disposition function below will then classify an
# explicitly planned/primitive selector according to its real status.
RETIRED_BOUNDED_IMPLEMENTED_EOC = {
    # Remaining mission workflows are still orchestration-only TODOs.
    *{
        ("eoc-effects", selector)
        for selector in {
        }
    },
    # The bounded vehicle, map, inventory, trade, and traversal renderers now
    # emit ordinary Lua callbacks over generation-safe handles.  They remain
    # bounded dispositions (unsupported legacy shapes still fail closed), but
    # no longer belong in the primitive-only bucket.
    # Condition selectors with no corresponding typed query.  Constant or
    # snapshot-backed predicates elsewhere in this file remain bounded.
    *{
        ("eoc-conditions", selector)
        for selector in {
        }
    },
}

BOUNDED_IMPLEMENTED_EOC_EXTRA_EVIDENCE = {
    ("eoc-effects", "copy_location"): [
        "src/domains/npc/npctalk.cpp", (
            'src/scripting/lua_platform/lua_platform_world.cpp'
        ), (
            'src/scripting/lua_platform/lua_platform_variables.cpp'
        ),
        (
            'tests/lua_platform_test_09_world_content_test.cpp'
        ), (
            'tests/lua_platform_variable_native_key_test.cpp'
        ),
        "tools/migrate_lua_first.py", "tools/test_migrate_lua_first.py",
    ],
    ("eoc-effects", "u_lose_mutation_type"): [
        "src/domains/npc/npctalk.cpp", "src/scripting/lua_platform/lua_platform_mutations.cpp",
        "tests/lua_platform_mutations_test.cpp",
    ],
    ("eoc-effects", "npc_lose_mutation_type"): [
        "src/domains/npc/npctalk.cpp", "src/scripting/lua_platform/lua_platform_mutations.cpp",
        "tests/lua_platform_mutations_test.cpp",
    ],
    ("eoc-effects", "location_variable_adjust"): [
        "src/domains/npc/npctalk.cpp", "src/scripting/lua_platform/lua_platform_bindings_coords.cpp",
        (
            'src/scripting/lua_platform/lua_platform_variables.cpp'
        ), (
            'tests/lua_platform_variable_native_key_test.cpp'
        ),
        "tests/lua_platform_random_range_test.cpp",
        "tools/migrate_lua_first.py", "tools/test_migrate_lua_first.py",
    ],
    ("eoc-effects", "npc_location_variable"): [
        "src/domains/npc/npctalk.cpp", "src/scripting/lua_platform/lua_platform_bindings_values.cpp",
        "tools/migrate_lua_first.py", "tools/test_migrate_lua_first.py",
    ],
    ("eoc-effects", "u_location_variable"): [
        "src/domains/npc/npctalk.cpp", "src/scripting/lua_platform/lua_platform_bindings_values.cpp",
        "tools/migrate_lua_first.py", "tools/test_migrate_lua_first.py",
    ],
    ("eoc-effects", "u_query_tile"): [
        "src/domains/npc/npctalk.cpp", "src/scripting/lua_platform/lua_platform_interaction.cpp",
        "tools/migrate_lua_first.py", "tools/test_migrate_lua_first.py",
    ],
    ("eoc-effects", "u_query_omt"): [
        "src/domains/npc/npctalk.cpp", "src/scripting/lua_platform/lua_platform_interaction.cpp",
        "tools/migrate_lua_first.py", "tools/test_migrate_lua_first.py",
    ],
    ("eoc-effects", "u_choose_adjacent_highlight"): [
        "src/domains/npc/npctalk.cpp", "src/scripting/lua_platform/lua_platform_interaction.cpp",
        "tools/migrate_lua_first.py", "tools/test_migrate_lua_first.py",
    ],
    ("eoc-effects", "npc_choose_adjacent_highlight"): [
        "src/domains/npc/npctalk.cpp", "src/scripting/lua_platform/lua_platform_interaction.cpp",
        "tools/migrate_lua_first.py", "tools/test_migrate_lua_first.py",
    ],
    ("eoc-effects", "npc_query_tile"): [
        "src/domains/npc/npctalk.cpp", "src/scripting/lua_platform/lua_platform_interaction.cpp",
        "tools/migrate_lua_first.py", "tools/test_migrate_lua_first.py",
    ],
    ("eoc-effects", "npc_query_omt"): [
        "src/domains/npc/npctalk.cpp", "src/scripting/lua_platform/lua_platform_interaction.cpp",
        "tools/migrate_lua_first.py", "tools/test_migrate_lua_first.py",
    ],
    ("eoc-effects", "goto_location"): [
        "src/domains/npc/npctalk_funcs.cpp",
        "src/scripting/lua_platform/lua_platform_npcs.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
        "tools/migrate_lua_first.py",
        "tools/test_migrate_lua_first.py",
        "data/lua/LUA_FIRST_PLATFORM.md",
    ],
    ("eoc-effects", "alter_timed_events"): [
        "src/domains/systems/timed_event.cpp", "src/scripting/lua_platform/lua_platform_time.cpp",
    ],
    ("eoc-effects", "dimension_name"): [
        "src/domains/npc/npctalk.cpp", "src/scripting/lua_platform/lua_platform_runtime.cpp",
    ],
    ("eoc-effects", "mirror_coordinates"): [
        "src/domains/npc/npctalk.cpp", "src/domains/map/point.cpp", (
            'src/scripting/lua_platform/lua_platform_bindings_coords.cpp'
        ),
        "src/scripting/lua_platform/lua_platform_variables.cpp", "tests/point_test.cpp",
        "tests/lua_platform_variable_native_key_test.cpp",
    ],
    ("eoc-effects", "closest_city"): [
        "src/domains/npc/npctalk.cpp", "src/domains/systems/overmapbuffer.cpp",
        "src/scripting/lua_platform/lua_platform_overmap.cpp",
    ],
    ("eoc-effects", "transform_line"): [
        "src/domains/npc/npctalk.cpp", "src/domains/map/map.cpp", "src/scripting/lua_platform/lua_platform_world.cpp",
    ],
    ("eoc-effects", "npc_teleport"): [
        "src/domains/npc/npctalk.cpp", "src/scripting/lua_platform/lua_platform_world_services.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
        "tools/migrate_lua_first.py", "tools/test_migrate_lua_first.py",
        "data/lua/LUA_FIRST_PLATFORM.md",
    ],
    ("eoc-effects", "u_teleport"): [
        "src/domains/npc/npctalk.cpp", "src/scripting/lua_platform/lua_platform_world_services.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
        "tools/migrate_lua_first.py", "tools/test_migrate_lua_first.py",
        "data/lua/LUA_FIRST_PLATFORM.md",
    ],
    ("eoc-conditions", "line_of_sight"): ["src/domains/dialogue/condition.cpp"],
    ("eoc-conditions", "u_is_alive"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_creatures.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-conditions", "npc_is_alive"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_creatures.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-conditions", "u_is_underwater"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_creatures.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-conditions", "npc_is_underwater"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_creatures.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-conditions", "u_has_part_temp"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_creatures.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-conditions", "npc_has_part_temp"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_creatures.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-conditions", "u_friend"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/dialogue/talker.h",
        "src/domains/dialogue/talker_npc.cpp",
        "src/domains/npc/npc.cpp",
        "src/scripting/lua_platform/lua_platform_npcs.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
        "tests/lua_platform_npc_relationship_test.cpp",
        "tools/migrate_lua_first.py",
        "tools/test_migrate_lua_first.py",
    ],
    ("eoc-conditions", "u_are_owed"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/dialogue/talker.h",
        "src/domains/dialogue/talker_npc.cpp",
        "src/scripting/lua_platform/lua_platform_npcs.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
        "tests/lua_platform_npc_relationship_test.cpp",
        "tools/migrate_lua_first.py",
        "tools/test_migrate_lua_first.py",
    ],
    ("eoc-conditions", "u_has_faction_trust"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_factions.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
        "tests/lua_platform_npc_relationship_test.cpp",
        "tools/migrate_lua_first.py",
        "tools/test_migrate_lua_first.py",
    ],
    ("eoc-conditions", "u_has_effect"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_effects.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
        "tests/lua_platform_effects_test.cpp",
        "tools/migrate_lua_first.py",
        "tools/test_migrate_lua_first.py",
    ],
    ("eoc-conditions", "u_has_any_effect"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_effects.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
        "tests/lua_platform_effects_test.cpp",
        "tools/migrate_lua_first.py",
        "tools/test_migrate_lua_first.py",
    ],
    ("eoc-conditions", "npc_has_effect"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_effects.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
        "tests/lua_platform_effects_test.cpp",
        "tools/migrate_lua_first.py",
        "tools/test_migrate_lua_first.py",
    ],
    ("eoc-conditions", "npc_has_any_effect"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_effects.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
        "tests/lua_platform_effects_test.cpp",
        "tools/migrate_lua_first.py",
        "tools/test_migrate_lua_first.py",
    ],
    ("eoc-conditions", "expects_vars"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_runtime.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
        "tools/migrate_lua_first.py",
        "tools/test_migrate_lua_first.py",
    ],
    ("eoc-conditions", "math"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_runtime.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
        "tools/migrate_lua_first.py",
        "tools/test_migrate_lua_first.py",
    ],
    ("eoc-effects", "npc_add_wound"): [
        "src/domains/npc/npctalk.cpp",
        "src/domains/character/bodypart.cpp",
        "src/domains/character/wound.cpp",
        "src/scripting/lua_platform/lua_platform_runtime.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
        "tools/migrate_lua_first.py",
        "tools/test_migrate_lua_first.py",
        "tests/lua_platform_test.cpp",
    ],
    ("eoc-effects", "npc_remove_wound"): [
        "src/domains/npc/npctalk.cpp",
        "src/domains/character/bodypart.cpp",
        "src/domains/character/wound.cpp",
        "src/scripting/lua_platform/lua_platform_runtime.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
        "tools/migrate_lua_first.py",
        "tools/test_migrate_lua_first.py",
        "tests/lua_platform_test.cpp",
    ],
    ("eoc-effects", "u_add_wound"): [
        "src/domains/npc/npctalk.cpp",
        "src/domains/character/bodypart.cpp",
        "src/domains/character/wound.cpp",
        "src/scripting/lua_platform/lua_platform_runtime.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
        "tools/migrate_lua_first.py",
        "tools/test_migrate_lua_first.py",
        "tests/lua_platform_test.cpp",
    ],
    ("eoc-effects", "u_remove_wound"): [
        "src/domains/npc/npctalk.cpp",
        "src/domains/character/bodypart.cpp",
        "src/domains/character/wound.cpp",
        "src/scripting/lua_platform/lua_platform_runtime.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
        "tools/migrate_lua_first.py",
        "tools/test_migrate_lua_first.py",
        "tests/lua_platform_test.cpp",
    ],
    ("eoc-effects", "npc_add_var"): [
        "src/scripting/lua_platform/lua_platform_variables.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
        "data/lua/types/ccb_platform_v1.d.lua",
        "tools/migrate_lua_first.py",
        "tools/test_migrate_lua_first.py",
    ],
    ("eoc-effects", "u_add_var"): [
        "src/scripting/lua_platform/lua_platform_variables.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
        "data/lua/types/ccb_platform_v1.d.lua",
        "tools/migrate_lua_first.py",
        "tools/test_migrate_lua_first.py",
    ],
    ("eoc-effects", "math"): [
        "src/scripting/lua_platform/lua_platform_variables.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
        "tools/migrate_lua_first.py",
        "tools/test_migrate_lua_first.py",
    ],
    ("eoc-effects", "copy_var"): [
        "src/scripting/lua_platform/lua_platform_variables.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
        "tools/migrate_lua_first.py",
        "tools/test_migrate_lua_first.py",
    ],
    ("eoc-effects", "set_string_var"): [
        "src/scripting/lua_platform/lua_platform_variables.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
        "tools/migrate_lua_first.py",
        "tools/test_migrate_lua_first.py",
    ],
    ("eoc-effects", "npc_deal_damage"): [
        "src/domains/npc/npctalk.cpp",
        "src/domains/creatures/creature.cpp",
        "src/domains/character/character_health.cpp",
        "src/scripting/lua_platform/lua_platform_creatures.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
        "data/lua/types/ccb_platform_v1.d.lua",
        "tools/migrate_lua_first.py",
        "tools/test_migrate_lua_first.py",
        "tests/lua_platform_test.cpp",
    ],
    ("eoc-effects", "u_deal_damage"): [
        "src/domains/npc/npctalk.cpp",
        "src/domains/creatures/creature.cpp",
        "src/domains/character/character_health.cpp",
        "src/scripting/lua_platform/lua_platform_creatures.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
        "data/lua/types/ccb_platform_v1.d.lua",
        "tools/migrate_lua_first.py",
        "tools/test_migrate_lua_first.py",
        "tests/lua_platform_test.cpp",
    ],
    ("eoc-effects", "assign_mission"): [
        "src/domains/npc/npctalk.cpp",
    ],
    ("eoc-effects", "npc_set_fac_relation"): [
        "src/domains/npc/npctalk.cpp",
        "src/domains/dialogue/talker_character.cpp",
        "src/scripting/lua_platform/lua_platform_creatures.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
        "data/lua/types/ccb_platform_v1.d.lua",
        "tools/migrate_lua_first.py",
        "tools/test_migrate_lua_first.py",
        "tests/lua_platform_test.cpp",
    ],
    ("eoc-effects", "u_add_faction_trust"): [
        "src/domains/npc/npctalk.cpp",
        "src/scripting/lua_platform/lua_platform_creatures.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
        "data/lua/types/ccb_platform_v1.d.lua",
        "tools/migrate_lua_first.py",
        "tools/test_migrate_lua_first.py",
        "tests/lua_platform_test.cpp",
    ],
    ("eoc-effects", "u_set_fac_relation"): [
        "src/scripting/lua_platform/lua_platform_factions.cpp",
    ],
    ("eoc-effects", "u_set_flag"): [
        "src/scripting/lua_platform/lua_platform_items.cpp",
    ],
    ("eoc-effects", "u_unset_flag"): [
        "src/scripting/lua_platform/lua_platform_items.cpp",
    ],
    ("eoc-effects", "set_browsed"): [
        "src/domains/npc/npctalk.cpp",
        "src/scripting/lua_platform/lua_platform_items.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-effects", "transform_item"): [
        "src/domains/npc/npctalk.cpp",
        "src/scripting/lua_platform/lua_platform_items.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-effects", "npc_prevent_death"): [
        "src/domains/npc/npc.cpp",
        "src/scripting/lua_platform/lua_platform_mapgen_dispatch.cpp",
        "src/scripting/lua_platform/lua_platform_hooks.cpp",
    ],
    ("eoc-effects", "u_prevent_death"): [
        "src/game.cpp",
        "src/scripting/lua_platform/lua_platform_mapgen_dispatch.cpp",
        "src/scripting/lua_platform/lua_platform_hooks.cpp",
    ],
    ("eoc-conditions", "u_has_cash"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_creatures.cpp",
        "src/domains/character/character.h",
    ],
    ("eoc-conditions", "u_has_camp"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_camps.cpp",
    ],
    ("eoc-conditions", "u_has_mission"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_missions.cpp",
    ],
    ("eoc-conditions", "u_has_profession"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_creatures.cpp",
        "src/domains/systems/profession.h",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-conditions", "u_has_flag"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_creatures.cpp",
        "src/domains/character/character.h",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-conditions", "u_is_outside"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_creatures.cpp",
    ],
    ("eoc-conditions", "map_furniture_with_flag"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_runtime.cpp",
    ],
    ("eoc-conditions", "map_terrain_id"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_runtime.cpp",
    ],
    ("eoc-conditions", "map_furniture_id"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_runtime.cpp",
    ],
    ("eoc-conditions", "map_field_id"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_runtime.cpp",
    ],
    ("eoc-conditions", "map_terrain_with_flag"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_runtime.cpp",
    ],
    ("eoc-conditions", "map_in_city"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_overmap.cpp",
    ],
    ("eoc-conditions", "map_is_outside"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_runtime.cpp",
    ],
    ("eoc-conditions", "u_is_on_terrain"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_runtime.cpp",
    ],
    ("eoc-conditions", "npc_is_on_terrain"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_runtime.cpp",
    ],
    ("eoc-conditions", "u_is_on_furniture"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_runtime.cpp",
    ],
    ("eoc-conditions", "npc_is_on_furniture"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_runtime.cpp",
    ],
    ("eoc-conditions", "u_is_in_field"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_runtime.cpp",
    ],
    ("eoc-conditions", "npc_is_in_field"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_runtime.cpp",
    ],
    ("eoc-conditions", "u_is_on_terrain_with_flag"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_runtime.cpp",
    ],
    ("eoc-conditions", "npc_is_on_terrain_with_flag"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_runtime.cpp",
    ],
    ("eoc-conditions", "u_is_on_furniture_with_flag"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_runtime.cpp",
    ],
    ("eoc-conditions", "npc_is_on_furniture_with_flag"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_runtime.cpp",
    ],
    ("eoc-conditions", "u_is_falling"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/dialogue/talker.h",
        "src/domains/dialogue/talker_vehicle.cpp",
    ],
    ("eoc-conditions", "npc_is_falling"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/dialogue/talker.h",
        "src/domains/dialogue/talker_vehicle.cpp",
    ],
    ("eoc-conditions", "u_is_floating"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/dialogue/talker.h",
        "src/domains/dialogue/talker_vehicle.cpp",
    ],
    ("eoc-conditions", "npc_is_floating"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/dialogue/talker.h",
        "src/domains/dialogue/talker_vehicle.cpp",
    ],
    ("eoc-conditions", "u_is_flying"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/dialogue/talker.h",
        "src/domains/dialogue/talker_vehicle.cpp",
    ],
    ("eoc-conditions", "npc_is_flying"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/dialogue/talker.h",
        "src/domains/dialogue/talker_vehicle.cpp",
    ],
    ("eoc-conditions", "u_is_sinking"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/dialogue/talker.h",
        "src/domains/dialogue/talker_vehicle.cpp",
    ],
    ("eoc-conditions", "npc_is_sinking"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/dialogue/talker.h",
        "src/domains/dialogue/talker_vehicle.cpp",
    ],
    ("eoc-conditions", "u_is_skidding"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/dialogue/talker.h",
        "src/domains/dialogue/talker_vehicle.cpp",
    ],
    ("eoc-conditions", "npc_is_skidding"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/dialogue/talker.h",
        "src/domains/dialogue/talker_vehicle.cpp",
    ],
    ("eoc-conditions", "u_need"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_creatures.cpp",
        "src/domains/character/character.h",
    ],
    ("eoc-conditions", "npc_need"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_creatures.cpp",
        "src/domains/character/character.h",
    ],
    ("eoc-conditions", "u_mission_complete"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/dialogue/talker.h",
    ],
    ("eoc-conditions", "u_mission_failed"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/dialogue/talker.h",
    ],
    ("eoc-conditions", "u_mission_goal"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/dialogue/talker.h",
    ],
    ("eoc-conditions", "u_mission_incomplete"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/dialogue/talker.h",
    ],
    ("eoc-conditions", "u_has_available_mission"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/dialogue/talker.h",
    ],
    ("eoc-conditions", "u_has_many_available_missions"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/dialogue/talker.h",
    ],
    ("eoc-conditions", "u_has_no_available_mission"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/dialogue/talker.h",
    ],
    ("eoc-conditions", "u_aim_rule"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/dialogue/talker.h",
        "src/domains/dialogue/talker_npc.cpp",
    ],
    ("eoc-conditions", "u_engagement_rule"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/dialogue/talker.h",
        "src/domains/dialogue/talker_npc.cpp",
    ],
    ("eoc-conditions", "u_cbm_recharge_rule"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/dialogue/talker.h",
        "src/domains/dialogue/talker_npc.cpp",
    ],
    ("eoc-conditions", "u_cbm_reserve_rule"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/dialogue/talker.h",
        "src/domains/dialogue/talker_npc.cpp",
    ],
    ("eoc-conditions", "u_bodytype"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/dialogue/talker_character.cpp",
    ],
    ("eoc-conditions", "npc_bodytype"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/dialogue/talker_character.cpp",
    ],
    ("eoc-conditions", "u_can_float"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/dialogue/talker.h",
    ],
    ("eoc-conditions", "npc_can_float"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/dialogue/talker.h",
    ],
    ("eoc-conditions", "u_can_fly"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/dialogue/talker.h",
    ],
    ("eoc-conditions", "npc_can_fly"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/dialogue/talker.h",
    ],
    ("eoc-conditions", "u_following"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/dialogue/talker.h",
    ],
    ("eoc-conditions", "u_is_trait_purifiable"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/dialogue/talker_character.cpp",
        "src/scripting/lua_platform/lua_platform_mutations.cpp",
    ],
    ("eoc-conditions", "npc_is_trait_purifiable"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/dialogue/talker_character.cpp",
        "src/scripting/lua_platform/lua_platform_mutations.cpp",
    ],
    ("eoc-conditions", "u_available"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/character/effect.h",
    ],
    ("eoc-conditions", "u_rule"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/dialogue/talker.h",
        "src/domains/dialogue/talker_npc.cpp",
    ],
    ("eoc-conditions", "u_override"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/dialogue/talker.h",
        "src/domains/dialogue/talker_npc.cpp",
    ],
    ("eoc-conditions", "npc_rule"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/dialogue/talker.h",
        "src/domains/dialogue/talker_npc.cpp",
    ],
    ("eoc-conditions", "npc_override"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/dialogue/talker.h",
        "src/domains/dialogue/talker_npc.cpp",
    ],
    ("eoc-conditions", "npc_available"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/character/effect.h",
    ],
    ("eoc-conditions", "npc_following"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/dialogue/talker.h",
        "src/domains/dialogue/talker_npc.cpp",
    ],
    ("eoc-conditions", "npc_has_assigned_camp"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/npc/npc.h",
        "src/domains/dialogue/talker_npc.cpp",
    ],
    ("eoc-conditions", "npc_is_in_vehicle"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/dialogue/talker.h",
    ],
    ("eoc-conditions", "npc_controlling_vehicle"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/dialogue/talker.h",
    ],
    ("eoc-conditions", "npc_driving"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/dialogue/talker.h",
    ],
    ("eoc-conditions", "npc_is_riding"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/dialogue/talker.h",
    ],
    ("eoc-conditions", "npc_is_avatar_passenger"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/dialogue/talker.h",
    ],
    ("eoc-conditions", "npc_is_driven"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/dialogue/talker.h",
    ],
    ("eoc-conditions", "npc_is_remote_controlled"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/dialogue/talker.h",
    ],
    ("eoc-conditions", "npc_is_on_rails"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/dialogue/talker.h",
    ],
    ("eoc-conditions", "u_vehicle_owned_by_avatar"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/vehicles/vehicle.h",
    ],
    ("eoc-conditions", "npc_vehicle_owned_by_avatar"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/vehicles/vehicle.h",
    ],
    ("eoc-conditions", "has_alpha"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/dialogue/talker.h",
    ],
    ("eoc-conditions", "has_beta"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/dialogue/talker.h",
    ],
    ("eoc-conditions", "is_by_radio"): [
        "src/domains/dialogue/condition.cpp",
    ],
    ("eoc-conditions", "has_reason"): [
        "src/domains/dialogue/condition.cpp",
    ],
    ("eoc-conditions", "follower_present"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/dialogue/talker.h",
    ],
    ("eoc-conditions", "is_outside"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_runtime.cpp",
    ],
    ("eoc-conditions", "has_assigned_mission"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/missions/mission.h",
    ],
    ("eoc-conditions", "has_many_assigned_missions"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/missions/mission.h",
    ],
    ("eoc-conditions", "has_no_assigned_mission"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/missions/mission.h",
    ],
    ("eoc-conditions", "has_available_mission"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/dialogue/talker.h",
    ],
    ("eoc-conditions", "has_many_available_missions"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/dialogue/talker.h",
    ],
    ("eoc-conditions", "has_no_available_mission"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/dialogue/talker.h",
    ],
    ("eoc-conditions", "npc_has_available_mission"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/dialogue/talker.h",
    ],
    ("eoc-conditions", "npc_has_many_available_missions"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/dialogue/talker.h",
    ],
    ("eoc-conditions", "npc_has_no_available_mission"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/dialogue/talker.h",
    ],
    ("eoc-conditions", "mission_complete"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/missions/mission.h",
    ],
    ("eoc-conditions", "mission_incomplete"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/missions/mission.h",
    ],
    ("eoc-conditions", "mission_failed"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/missions/mission.h",
    ],
    ("eoc-conditions", "npc_mission_complete"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/missions/mission.h",
    ],
    ("eoc-conditions", "npc_mission_incomplete"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/missions/mission.h",
    ],
    ("eoc-conditions", "npc_mission_failed"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/missions/mission.h",
    ],
    ("eoc-conditions", "u_safe_mode_trigger"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_runtime.cpp",
        "src/avatar.h",
    ],
    ("eoc-conditions", "u_has_part_flag"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/dialogue/talker.h",
    ],
    ("eoc-conditions", "npc_has_part_flag"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/dialogue/talker.h",
    ],
    ("eoc-conditions", "u_has_class"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/dialogue/talker.h",
        "src/domains/dialogue/talker_npc.cpp",
    ],
    ("eoc-conditions", "npc_has_profession"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_creatures.cpp",
    ],
    ("eoc-conditions", "npc_has_flag"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_creatures.cpp",
    ],
    ("eoc-conditions", "npc_is_wearing"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_items.cpp",
    ],
    ("eoc-conditions", "npc_has_pickup_list"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_npcs.cpp",
    ],
    ("eoc-conditions", "npc_has_class"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_npcs.cpp",
        "src/domains/dialogue/talker_npc.cpp",
    ],
    ("eoc-conditions", "npc_is_outside"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_runtime.cpp",
    ],
    ("eoc-conditions", "u_male"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_creatures.cpp",
    ],
    ("eoc-conditions", "npc_male"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_creatures.cpp",
    ],
    ("eoc-conditions", "npc_female"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_creatures.cpp",
    ],
    ("eoc-conditions", "u_is_character"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_creatures.cpp",
    ],
    ("eoc-conditions", "npc_is_character"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_creatures.cpp",
    ],
    ("eoc-conditions", "npc_is_npc"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_npcs.cpp",
    ],
    ("eoc-conditions", "npc_aim_rule"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_npcs.cpp",
        "src/domains/npc/npc.h",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-conditions", "npc_engagement_rule"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_npcs.cpp",
        "src/domains/npc/npc.h",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-conditions", "npc_cbm_reserve_rule"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_npcs.cpp",
        "src/domains/npc/npc.h",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-conditions", "npc_cbm_recharge_rule"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_npcs.cpp",
        "src/domains/npc/npc.h",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-conditions", "npc_is_travelling"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_creatures.cpp",
        "src/domains/character/character.h",
    ],
    ("eoc-conditions", "at_safe_space"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_creatures.cpp",
        "src/scripting/lua_platform/lua_platform_overmap.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-conditions", "has_pickup_list"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_npcs.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-conditions", "player_see_npc"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_creatures.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-effects", "npc_add_wet"): [
        "src/domains/npc/npctalk.cpp",
        "src/domains/worldgen/weather.cpp",
        "src/scripting/lua_platform/lua_platform_creatures.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-effects", "npc_cancel_activity"): [
        "src/domains/npc/npctalk.cpp",
        "src/scripting/lua_platform/lua_platform_runtime.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-conditions", "is_day"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/systems/calendar.cpp",
        "src/domains/systems/calendar.h",
    ],
    ("eoc-conditions", "is_season"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/systems/calendar.cpp",
        "src/scripting/lua_platform/lua_platform_snapshots.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-conditions", "is_weather"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_weather.cpp",
        "src/scripting/lua_platform/lua_platform_bindings_values.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],

    ("eoc-conditions", "u_can_drop_weapon"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/combat/melee.cpp",
        "src/scripting/lua_platform/lua_platform_items.cpp",
        "src/scripting/lua_platform/lua_platform_martial_arts.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-conditions", "u_has_bionics"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_bionics.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-conditions", "player_see_u"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_creatures.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-conditions", "u_at_safe_space"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_creatures.cpp",
        "src/scripting/lua_platform/lua_platform_overmap.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-conditions", "u_has_pickup_list"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_npcs.cpp",
        "src/domains/npc/npctalk.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-conditions", "u_is_travelling"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_creatures.cpp",
        "src/domains/character/character.h",
    ],
    ("eoc-conditions", "u_has_activity"): [
        "src/domains/dialogue/condition.cpp",
        "src/activities/player_activity.cpp",
    ],
    ("eoc-conditions", "u_has_item"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_items.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-conditions", "u_is_wearing"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_runtime.cpp",
        "src/domains/character/character.h",
    ],
    ("eoc-conditions", "u_has_move_mode"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_creatures.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-conditions", "u_has_weapon"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/combat/melee.cpp",
        "src/scripting/lua_platform/lua_platform_items.cpp",
        "src/scripting/lua_platform/lua_platform_martial_arts.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-conditions", "u_has_wielded_with_flag"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/dialogue/talker_character.cpp",
        "src/scripting/lua_platform/lua_platform_items.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
        "tools/migrate_lua_first.py",
        "tools/test_migrate_lua_first.py",
        "tests/lua_platform_knowledge_semantics_test.cpp",
    ],
    ("eoc-conditions", "npc_has_worn_with_flag"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/dialogue/talker_character.cpp",
        "src/scripting/lua_platform/lua_platform_items.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
        "tools/migrate_lua_first.py",
        "tools/test_migrate_lua_first.py",
        "tests/lua_platform_knowledge_semantics_test.cpp",
    ],
    ("eoc-conditions", "u_has_worn_with_flag"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/dialogue/talker_character.cpp",
        "src/scripting/lua_platform/lua_platform_items.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
        "tools/migrate_lua_first.py",
        "tools/test_migrate_lua_first.py",
        "tests/lua_platform_knowledge_semantics_test.cpp",
    ],
    ("eoc-conditions", "npc_has_wielded_with_flag"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/dialogue/talker_character.cpp",
        "src/scripting/lua_platform/lua_platform_items.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
        "tools/migrate_lua_first.py",
        "tools/test_migrate_lua_first.py",
        "tests/lua_platform_knowledge_semantics_test.cpp",
    ],
    ("eoc-conditions", "u_has_any_trait"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_mutations.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-conditions", "u_has_martial_art"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_martial_arts.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-conditions", "u_using_martial_art"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_martial_arts.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-conditions", "u_has_proficiency"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_proficiencies.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-conditions", "u_has_trait"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_mutations.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-conditions", "u_know_recipe"): [
        "src/domains/dialogue/condition.cpp",
        "src/domains/character/character_crafting.cpp",
        "src/scripting/lua_platform/lua_platform_crafting.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-effects", "u_add_bionic"): [
        "src/domains/character/bionics.cpp",
        "src/scripting/lua_platform/lua_platform_bionics.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-effects", "npc_set_flag"): [
        "src/domains/systems/event_bus.cpp",
        "src/domains/npc/npctalk.cpp",
        "src/scripting/lua_platform/lua_platform_items.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-effects", "npc_unset_flag"): [
        "src/domains/systems/event_bus.cpp",
        "src/domains/npc/npctalk.cpp",
        "src/scripting/lua_platform/lua_platform_items.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-effects", "u_cancel_activity"): [
        "src/domains/npc/npctalk.cpp",
        "src/domains/character/character.cpp",
        "src/activities/player_activity.cpp",
    ],
    ("eoc-effects", "u_add_effect"): [
        "src/domains/npc/npctalk.cpp",
        "src/domains/creatures/creature.cpp",
        "src/scripting/lua_platform/lua_platform_effects.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-effects", "u_lose_bionic"): [
        "src/domains/character/bionics.cpp",
        "src/scripting/lua_platform/lua_platform_bionics.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-effects", "u_lose_effect"): [
        "src/domains/npc/npctalk.cpp",
        "src/domains/creatures/creature.cpp",
        "src/scripting/lua_platform/lua_platform_effects.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-effects", "u_learn_recipe"): [
        "src/domains/character/character_crafting.cpp",
        "src/scripting/lua_platform/lua_platform_crafting.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-effects", "u_forget_recipe"): [
        "src/domains/character/character_crafting.cpp",
        "src/scripting/lua_platform/lua_platform_crafting.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-effects", "u_learn_martial_art"): [
        "src/domains/character/character_martial_arts.cpp",
        "src/scripting/lua_platform/lua_platform_martial_arts.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-effects", "u_add_wet"): [
        "src/domains/npc/npctalk.cpp",
        "src/domains/worldgen/weather.cpp",
        "src/scripting/lua_platform/lua_platform_creatures.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-effects", "u_forget_martial_art"): [
        "src/domains/character/character_martial_arts.cpp",
        "src/scripting/lua_platform/lua_platform_martial_arts.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-effects", "u_add_morale"): [
        "src/domains/npc/npctalk.cpp",
        "src/domains/dialogue/talker_character.cpp",
        "src/domains/character/character_morale.cpp",
        "src/domains/character/morale.cpp",
        "src/domains/character/morale_types.cpp",
    ],
    ("eoc-effects", "u_lose_morale"): [
        "src/domains/npc/npctalk.cpp",
        "src/domains/dialogue/talker_character.cpp",
        "src/domains/character/character_morale.cpp",
        "src/domains/character/morale.cpp",
        "src/domains/character/morale_types.cpp",
    ],
    ("eoc-effects", "u_lose_var"): [
        "src/domains/npc/npctalk.cpp",
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_variables.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-effects", "npc_lose_var"): [
        "src/domains/npc/npctalk.cpp",
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_variables.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-effects", "u_message"): [
        "src/domains/npc/npctalk.cpp",
    ],
    ("eoc-effects", "npc_message"): [
        "src/domains/npc/npctalk.cpp",
    ],
    ("eoc-effects", "u_activate_trait"): [
        "src/domains/npc/npctalk.cpp",
        "src/domains/dialogue/talker_character.cpp",
        "src/scripting/lua_platform/lua_platform_mutations.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-effects", "u_deactivate_trait"): [
        "src/domains/npc/npctalk.cpp",
        "src/domains/dialogue/talker_character.cpp",
        "src/scripting/lua_platform/lua_platform_mutations.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-effects", "npc_activate_trait"): [
        "src/domains/npc/npctalk.cpp",
        "src/domains/dialogue/talker_character.cpp",
        "src/scripting/lua_platform/lua_platform_mutations.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-effects", "npc_deactivate_trait"): [
        "src/domains/npc/npctalk.cpp",
        "src/domains/dialogue/talker_character.cpp",
        "src/scripting/lua_platform/lua_platform_mutations.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-effects", "npc_mutate"): [
        "src/domains/npc/npctalk.cpp",
        "src/domains/character/mutation.cpp",
        "src/scripting/lua_platform/lua_platform_mutations.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-effects", "npc_mutate_category"): [
        "src/domains/npc/npctalk.cpp",
        "src/domains/character/mutation.cpp",
        "src/scripting/lua_platform/lua_platform_mutations.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-effects", "npc_mutate_towards"): [
        "src/domains/npc/npctalk.cpp",
        "src/domains/character/mutation.cpp",
        "src/scripting/lua_platform/lua_platform_mutations.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-effects", "u_mutate"): [
        "src/domains/npc/npctalk.cpp",
        "src/domains/character/mutation.cpp",
        "src/scripting/lua_platform/lua_platform_mutations.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-effects", "u_mutate_category"): [
        "src/domains/npc/npctalk.cpp",
        "src/domains/character/mutation.cpp",
        "src/scripting/lua_platform/lua_platform_mutations.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-effects", "u_mutate_towards"): [
        "src/domains/npc/npctalk.cpp",
        "src/domains/character/mutation.cpp",
        "src/scripting/lua_platform/lua_platform_mutations.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
}

# Proven Character targets and supported ID/variant expressions now render
# native actions. This is source-level bounded coverage,
# not semantic acceptance.
for _prefix in ("u_", "npc_"):
    for _operation, _method in (
        ("add_trait", "replace"), ("lose_trait", "erase"),
        ("activate_trait", "invoke_activation"),
        ("deactivate_trait", "invoke_activation"),
    ):
        _key = ("eoc-effects", _prefix + _operation)
        BOUNDED_IMPLEMENTED_EOC[_key] = "services.mutations." + _method
        BOUNDED_IMPLEMENTED_EOC_EXTRA_EVIDENCE[_key] = [
            "src/domains/npc/npctalk.cpp", "src/domains/character/mutation.cpp",
            "src/scripting/lua_platform/lua_platform_mutations.cpp",
            "tests/lua_platform_mutations_test.cpp",
            "tools/test_lua_mutation_migration.py",
        ]

# Named predicates carry dialogue-local state and dynamic lookup semantics.
# Existing Lua lowering is bounded (for example, test_eoc only inlines static
# known IDs); ordinary Lua control flow does not exempt these from acceptance.
for _inventory, _selector in (
    ("eoc-effects", "set_condition"),
    ("eoc-conditions", "get_condition"),
    ("eoc-conditions", "test_eoc"),
):
    _key = (_inventory, _selector)
    BOUNDED_IMPLEMENTED_EOC[_key] = "native-lua-predicate-context"
    BOUNDED_IMPLEMENTED_EOC_EXTRA_EVIDENCE[_key] = [
        "src/domains/dialogue/condition.cpp", "src/domains/npc/npctalk.cpp", "src/domains/dialogue/dialogue.h",
        "tools/migrate_lua_first.py", "tools/test_migrate_lua_first.py",
    ]

EXPLICIT_PRIMITIVE_EOC = {
    # These also require engine behavior: persisted scheduling and actor
    # context, player presentation, or weighted random selection.
    # is not evidence that their complete native semantics have been accepted.
    ("eoc-effects", "foreach"): "services.registry-and-variables",
    ("eoc-effects", "run_eocs"): "ccb.tasks-and-actor-context",
    ("eoc-effects", "run_eoc_selector"): "ccb.presentation.choose",
    ("eoc-effects", "weighted_list_eocs"): "services.random",
    ("eoc-conditions", "is_rotten"): "services.items",
    ("eoc-conditions", "npc_can_drop_weapon"): (
        "services.inventory-and-martial-arts"
    ),
    ("eoc-conditions", "npc_has_activity"): "services.activities",
    ("eoc-conditions", "npc_has_item"): "services.inventory",
    ("eoc-conditions", "npc_has_move_mode"): "services.characters.movement",
    ("eoc-conditions", "npc_has_weapon"): (
        "services.inventory-and-martial-arts"
    ),
    ("eoc-effects", "assign_mission"): "services.missions-and-dialogue",
    ("eoc-effects", "give_aid"): "services.characters-and-effects",
    ("eoc-effects", "give_equipment"): "services.inventory-and-presentation",
    ("eoc-effects", "npc_assign_activity"): "services.activities",
    ("eoc-effects", "u_assign_activity"): "services.activities",
    ("eoc-effects", "u_set_flag"): "services.items",
    ("eoc-effects", "u_unset_flag"): "services.items",
    ("eoc-effects", "u_set_goal"): "services.npcs",
    ("eoc-effects", "npc_set_goal"): "services.npcs",
    ("eoc-effects", "u_set_guard_pos"): "services.npcs",
    ("eoc-effects", "npc_set_guard_pos"): "services.npcs",
}

EXPLICIT_PRIMITIVE_EOC_EXTRA_EVIDENCE = {
    **{
        ("eoc-effects", selector): [
            "src/domains/npc/npctalk.cpp",
            "src/scripting/lua_platform/lua_platform_runtime_services.cpp",
            "tools/migrate_lua_first.py",
            "tools/test_migrate_lua_first.py",
        ]
        for selector in (
            "foreach", "run_eocs", "run_eoc_selector", "weighted_list_eocs"
        )
    },
    ("eoc-effects", "u_add_trait"): [
        "src/scripting/lua_platform/lua_platform_mutations.cpp",
        "tests/lua_platform_mutations_test.cpp",
        "tools/migrate_lua_first.py", "tools/test_lua_mutation_migration.py",
        "data/lua/LUA_FIRST_PLATFORM.md",
    ],
    ("eoc-effects", "u_lose_trait"): [
        "src/scripting/lua_platform/lua_platform_mutations.cpp",
        "tests/lua_platform_mutations_test.cpp",
        "tools/migrate_lua_first.py", "tools/test_lua_mutation_migration.py",
        "data/lua/LUA_FIRST_PLATFORM.md",
    ],
    ("eoc-effects", "u_activate_trait"): [
        "src/scripting/lua_platform/lua_platform_mutations.cpp",
        "tests/lua_platform_mutations_test.cpp",
        "tools/migrate_lua_first.py", "tools/test_lua_mutation_migration.py",
        "data/lua/LUA_FIRST_PLATFORM.md",
    ],
    ("eoc-effects", "u_deactivate_trait"): [
        "src/scripting/lua_platform/lua_platform_mutations.cpp",
        "tests/lua_platform_mutations_test.cpp",
        "tools/migrate_lua_first.py", "tools/test_lua_mutation_migration.py",
        "data/lua/LUA_FIRST_PLATFORM.md",
    ],
    ("eoc-effects", "npc_add_trait"): [
        "src/scripting/lua_platform/lua_platform_mutations.cpp",
        "tests/lua_platform_mutations_test.cpp",
        "tools/migrate_lua_first.py", "tools/test_lua_mutation_migration.py",
        "data/lua/LUA_FIRST_PLATFORM.md",
    ],
    ("eoc-effects", "npc_lose_trait"): [
        "src/scripting/lua_platform/lua_platform_mutations.cpp",
        "tests/lua_platform_mutations_test.cpp",
        "tools/migrate_lua_first.py", "tools/test_lua_mutation_migration.py",
        "data/lua/LUA_FIRST_PLATFORM.md",
    ],
    ("eoc-effects", "npc_activate_trait"): [
        "src/scripting/lua_platform/lua_platform_mutations.cpp",
        "tests/lua_platform_mutations_test.cpp",
        "tools/migrate_lua_first.py", "tools/test_lua_mutation_migration.py",
        "data/lua/LUA_FIRST_PLATFORM.md",
    ],
    ("eoc-effects", "npc_deactivate_trait"): [
        "src/scripting/lua_platform/lua_platform_mutations.cpp",
        "tests/lua_platform_mutations_test.cpp",
        "tools/migrate_lua_first.py", "tools/test_lua_mutation_migration.py",
        "data/lua/LUA_FIRST_PLATFORM.md",
    ],
    ("eoc-effects", "add_debt"): [
        "src/domains/npc/npctalk.cpp",
        "src/domains/dialogue/talker_npc.cpp",
        "src/scripting/lua_platform/lua_platform_npcs.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-effects", "npc_add_wet"): [
        "src/domains/npc/npctalk.cpp",
        "src/domains/worldgen/weather.cpp",
        "src/scripting/lua_platform/lua_platform_creatures.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-effects", "npc_assign_activity"): [
        "src/domains/npc/npctalk.cpp",
        "src/scripting/lua_platform/lua_platform_runtime.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-effects", "u_assign_activity"): [
        "src/domains/npc/npctalk.cpp",
        "src/scripting/lua_platform/lua_platform_runtime.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-effects", "u_set_goal"): [
        "src/domains/npc/npctalk.cpp", "src/scripting/lua_platform/lua_platform_npcs.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
        "tools/migrate_lua_first.py", "tools/test_migrate_lua_first.py",
        "data/lua/LUA_FIRST_PLATFORM.md",
    ],
    ("eoc-effects", "npc_set_goal"): [
        "src/domains/npc/npctalk.cpp", "src/scripting/lua_platform/lua_platform_npcs.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
        "tools/migrate_lua_first.py", "tools/test_migrate_lua_first.py",
        "data/lua/LUA_FIRST_PLATFORM.md",
    ],
    ("eoc-effects", "u_set_guard_pos"): [
        "src/domains/npc/npctalk.cpp", "src/scripting/lua_platform/lua_platform_npcs.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
        "tools/migrate_lua_first.py", "tools/test_migrate_lua_first.py",
        "data/lua/LUA_FIRST_PLATFORM.md",
    ],
    ("eoc-effects", "npc_set_guard_pos"): [
        "src/domains/npc/npctalk.cpp", "src/scripting/lua_platform/lua_platform_npcs.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
        "tools/migrate_lua_first.py", "tools/test_migrate_lua_first.py",
        "data/lua/LUA_FIRST_PLATFORM.md",
    ],
    ("eoc-conditions", "at_safe_space"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_creatures.cpp",
        "src/scripting/lua_platform/lua_platform_overmap.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-conditions", "npc_at_safe_space"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_creatures.cpp",
        "src/scripting/lua_platform/lua_platform_overmap.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-conditions", "follower_present"): [
        "src/scripting/lua_platform/lua_platform_world_info.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-conditions", "has_alpha"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_mapgen_dispatch.cpp",
        "src/scripting/lua_platform/lua_platform_runtime.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-conditions", "has_beta"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_mapgen_dispatch.cpp",
        "src/scripting/lua_platform/lua_platform_runtime.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-conditions", "has_pickup_list"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_npcs.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-conditions", "has_reason"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_mapgen_dispatch.cpp",
        "src/scripting/lua_platform/lua_platform_runtime.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-conditions", "is_by_radio"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_mapgen_dispatch.cpp",
        "src/scripting/lua_platform/lua_platform_runtime.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-conditions", "is_rotten"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_items.cpp",
        "src/item.h",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-conditions", "npc_is_travelling"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_creatures.cpp",
        "src/domains/character/character.h",
    ],
    ("eoc-conditions", "player_see_npc"): [
        "src/domains/dialogue/condition.cpp",
        "src/scripting/lua_platform/lua_platform_creatures.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-conditions", "npc_can_drop_weapon"): [
        "src/domains/combat/melee.cpp", "src/scripting/lua_platform/lua_platform_items.cpp",
        "src/scripting/lua_platform/lua_platform_martial_arts.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-conditions", "npc_has_activity"): [
        "src/domains/dialogue/condition.cpp", "src/activities/player_activity.cpp",
    ],
    ("eoc-conditions", "npc_has_item"): [
        "src/domains/dialogue/condition.cpp", "src/scripting/lua_platform/lua_platform_items.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-conditions", "npc_has_move_mode"): [
        "src/domains/dialogue/condition.cpp", "src/scripting/lua_platform/lua_platform_creatures.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-conditions", "npc_has_weapon"): [
        "src/domains/combat/melee.cpp", "src/scripting/lua_platform/lua_platform_items.cpp",
        "src/scripting/lua_platform/lua_platform_martial_arts.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-effects", "assign_mission"): [
        "src/domains/npc/npctalk.cpp", "src/scripting/lua_platform/lua_platform_missions.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-effects", "follow"): [
        "src/scripting/lua_platform/lua_platform_world_info.cpp",
        "src/scripting/lua_platform/lua_platform_npcs.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-effects", "give_aid"): [
        "src/scripting/lua_platform/lua_platform_creatures.cpp",
        "src/scripting/lua_platform/lua_platform_effects.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-effects", "give_equipment"): [
        "src/scripting/lua_platform/lua_platform_items.cpp",
        "src/scripting/lua_platform/lua_platform_interaction.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-effects", "map_spawn_item"): [
        "src/domains/npc/npctalk.cpp", "src/scripting/lua_platform/lua_platform_world.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-effects", "npc_cancel_activity"): [
        "src/domains/npc/npctalk.cpp", "src/domains/character/character.cpp", "src/activities/player_activity.cpp",
    ],
    ("eoc-effects", "npc_set_fac_relation"): [
        "src/domains/npc/npctalk.cpp",
        "src/domains/dialogue/talker_character.cpp",
        "src/scripting/lua_platform/lua_platform_factions.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-effects", "u_set_fac_relation"): [
        "src/domains/npc/npctalk.cpp",
        "src/domains/dialogue/talker_character.cpp",
        "src/scripting/lua_platform/lua_platform_factions.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-effects", "lightning"): [
        "src/domains/npc/npctalk.cpp",
        "src/scripting/lua_platform/lua_platform_weather.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-effects", "next_weather"): [
        "src/domains/npc/npctalk.cpp",
        "src/scripting/lua_platform/lua_platform_weather.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-effects", "sample_range"): [
        "src/domains/npc/npctalk.cpp",
        "src/scripting/lua_platform/lua_platform_runtime.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-effects", "npc_set_fault"): [
        "src/domains/npc/npctalk.cpp",
        "src/scripting/lua_platform/lua_platform_items.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-effects", "npc_set_random_fault_of_type"): [
        "src/domains/npc/npctalk.cpp",
        "src/scripting/lua_platform/lua_platform_items.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-effects", "u_add_faction_trust"): [
        "src/domains/npc/npctalk.cpp",
        "src/domains/dialogue/talker_character.cpp",
        "src/scripting/lua_platform/lua_platform_factions.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-effects", "u_set_flag"): [
        "src/domains/npc/npctalk.cpp", "src/scripting/lua_platform/lua_platform_items.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
    ("eoc-effects", "u_unset_flag"): [
        "src/domains/npc/npctalk.cpp", "src/scripting/lua_platform/lua_platform_items.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
    ],
}

EXPLICIT_PLANNED_EOC = {
    ("eoc-effects", "goto_location"): "workflows.npc-navigation",
    ("eoc-effects", "morale_chat_activity"): "workflows.socialize",
    ("eoc-effects", "npc_activate"): "services.items-and-characters",
    ("eoc-effects", "npc_deal_damage"): "services.combat",
    ("eoc-effects", "npc_pick_bodypart"): "services.body-parts-and-wounds",
    ("eoc-effects", "npc_set_fault"): "services.items",
    ("eoc-effects", "npc_set_random_fault_of_type"): "services.items",
    ("eoc-effects", "u_activate"): "services.items-and-characters",
    ("eoc-effects", "u_deal_damage"): "services.combat",
    ("eoc-effects", "u_pick_bodypart"): "services.body-parts-and-wounds",
    ("eoc-effects", "u_set_fault"): "services.items",
    ("eoc-effects", "u_set_random_fault_of_type"): "services.items",
    ("eoc-effects", "revert_activity"): "services.npc-work",
    ("eoc-effects", "u_travel_to_dimension"): "workflows.dimension-travel",
}

EXPLICIT_PLANNED_EOC_EXTRA_EVIDENCE = {
    ("eoc-effects", "goto_location"): ["src/domains/npc/npctalk_funcs.cpp"],
    ("eoc-effects", "morale_chat_activity"): ["src/domains/npc/npctalk_funcs.cpp"],
    ("eoc-effects", "npc_activate"): [
        "src/domains/npc/npctalk.cpp", "src/scripting/lua_platform/lua_platform_items.cpp",
        "tools/migrate_lua_first.py", "tools/test_migrate_lua_first.py",
        "data/lua/LUA_FIRST_PLATFORM.md",
    ],
    ("eoc-effects", "u_activate"): [
        "src/domains/npc/npctalk.cpp", "src/scripting/lua_platform/lua_platform_items.cpp",
        "tools/migrate_lua_first.py", "tools/test_migrate_lua_first.py",
        "data/lua/LUA_FIRST_PLATFORM.md",
    ],
    ("eoc-effects", "npc_assign_activity"): [
        "src/domains/npc/npctalk.cpp", "src/domains/character/character.cpp",
    ],
    ("eoc-effects", "u_assign_activity"): [
        "src/domains/npc/npctalk.cpp", "src/domains/character/character.cpp",
    ],
    ("eoc-effects", "npc_add_wet"): ["src/domains/worldgen/weather.cpp", "src/domains/character/suffer.cpp"],
    ("eoc-effects", "u_add_wet"): ["src/domains/worldgen/weather.cpp", "src/domains/character/suffer.cpp"],
    ("eoc-effects", "npc_pick_bodypart"): [
        "src/domains/npc/npctalk.cpp", "src/scripting/lua_platform/lua_platform_creatures.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
        "tools/migrate_lua_first.py", "tools/test_migrate_lua_first.py",
    ],
    ("eoc-effects", "u_pick_bodypart"): [
        "src/domains/npc/npctalk.cpp", "src/scripting/lua_platform/lua_platform_creatures.cpp",
        "data/lua/types/ccb_platform_v1.d.lua",
        "tools/migrate_lua_first.py", "tools/test_migrate_lua_first.py",
    ],
    ("eoc-effects", "npc_set_fault"): [
        "src/domains/npc/npctalk.cpp", "src/scripting/lua_platform/lua_platform_items.cpp",
    ],
    ("eoc-effects", "u_set_fault"): [
        "src/domains/npc/npctalk.cpp", "src/scripting/lua_platform/lua_platform_items.cpp",
    ],
    ("eoc-effects", "npc_set_random_fault_of_type"): [
        "src/domains/npc/npctalk.cpp", "src/scripting/lua_platform/lua_platform_items.cpp",
    ],
    ("eoc-effects", "u_set_random_fault_of_type"): [
        "src/domains/npc/npctalk.cpp", "src/scripting/lua_platform/lua_platform_items.cpp",
    ],
    ("eoc-effects", "revert_activity"): ["src/domains/npc/npc.cpp"],
    ("eoc-effects", "u_travel_to_dimension"): ["src/domains/npc/npctalk.cpp"],
}


def service_for(selector: str) -> str:
    value = selector.lower()
    groups = (
        (("item", "inventory", "wield", "weapon", "armor", "ammo"), "items"),
        (("recipe", "craft", "disassembly"), "crafting"),
        (("map", "terrain", "furniture", "field", "location"), "map"),
        (("vehicle", "veh_"), "vehicles"),
        (("mission",), "missions"),
        (("npc", "u_", "character", "talker"), "characters"),
        (("monster", "mon_", "mtype"), "creatures"),
        (("camp", "companion"), "camps"),
        (("weather", "season", "day", "time", "lightning"), "time-weather"),
        (("spell", "magic"), "magic"),
        (("bionic", "cbm"), "bionics"),
        (("mutation", "trait"), "mutations"),
        (("skill", "proficiency", "martial"), "skills"),
        (("sound", "music"), "audio"),
        (("faction",), "factions"),
        (("var", "state", "math", "debt"), "state-and-values"),
        (("message", "popup", "query", "menu"), "presentation"),
    )
    for needles, domain in groups:
        if any(needle in value for needle in needles):
            return domain
    return "gameplay"


def legacy_evidence(inventory: str, entry: dict) -> list[str]:
    """Point to the real inventory without importing legacy implementation
    paths."""
    del entry
    return [INVENTORY_PATHS[inventory]]


def normalize_evidence(inventory: str, values: list[str]) -> list[str]:
    """Keep generated evidence on the current Platform boundary only."""
    allowed = {
        "data/lua/types/ccb_platform_v1.d.lua",
        "tools/migrate_lua_first.py",
        "tools/test_migrate_lua_first.py",
        "tools/test_lua_mutation_migration.py",
    }
    normalized = {INVENTORY_PATHS[inventory]}
    for value in values:
        value = str(value)
        if (
            value in allowed or
            value.startswith("src/scripting/lua_platform") or
            (
                value.startswith("tests/") and
                "obj-lua" not in value
            ) or
            value.startswith("data/reference/json/")
        ):
            normalized.add(value)
    return sorted(normalized)


def disposition(inventory: str, selector: str, entry: dict) -> dict:
    if inventory == "json-object-types":
        if selector in IMPLEMENTED_JSON:
            implemented = IMPLEMENTED_JSON[selector]
            status = (
                "implemented_verified" if selector in IMPLEMENTED_VERIFIED
                else "implemented_unverified"
            )
            return {
                "inventory": inventory,
                "selector": selector,
                "target_kind": "platform_domain",
                "target": implemented["target"],
                "status": status,
                "legacy_dependency": "none",
                "evidence": implemented["evidence"],
            }
        if selector in BOUNDED_IMPLEMENTED_JSON:
            implemented = BOUNDED_IMPLEMENTED_JSON[selector]
            status = (
                "bounded_implemented_verified"
                if selector in BOUNDED_IMPLEMENTED_VERIFIED
                else "bounded_implemented_unverified"
            )
            return {
                "inventory": inventory,
                "selector": selector,
                "target_kind": "platform_domain",
                "target": implemented["target"],
                "status": status,
                "legacy_dependency": "none",
                "evidence": implemented["evidence"],
            }
        if selector in PLANNED_JSON:
            planned = PLANNED_JSON[selector]
            return {
                "inventory": inventory,
                "selector": selector,
                "target_kind": "platform_domain",
                "target": planned["target"],
                "status": "planned",
                "legacy_dependency": "public_legacy",
                "evidence": planned["evidence"],
            }
        if selector in {
            "EXTERNAL_OPTION", "WORLD_OPTION", "colordef", "test_data"
        }:
            return {
                "inventory": inventory,
                "selector": selector,
                "target_kind": "not_applicable",
                "target": "engine-owned-configuration",
                "status": "reviewed_not_applicable",
                "legacy_dependency": "none",
                "evidence": legacy_evidence(inventory, entry),
            }
        return {
            "inventory": inventory,
            "selector": selector,
            "target_kind": "platform_domain",
            "target": f"content.{service_for(selector)}",
            "status": "planned",
            "legacy_dependency": "public_legacy",
            "evidence": legacy_evidence(inventory, entry),
        }

    verified = VERIFIED_EOC.get((inventory, selector))
    if verified:
        return {
            "inventory": inventory,
            "selector": selector,
            "target_kind": "shared_service",
            "target": verified["target"],
            "status": "implemented_verified",
            "legacy_dependency": "none",
            "evidence": verified["evidence"],
        }
    bounded_target = BOUNDED_IMPLEMENTED_EOC.get((inventory, selector))
    if (
        bounded_target and
        (inventory, selector) not in RETIRED_BOUNDED_IMPLEMENTED_EOC
    ):
        return {
            "inventory": inventory,
            "selector": selector,
            "target_kind": "shared_service",
            "target": bounded_target,
            "status": "bounded_implemented_unverified",
            "legacy_dependency": "none",
            "evidence": (
                BOUNDED_IMPLEMENTED_EOC_EVIDENCE +
                BOUNDED_IMPLEMENTED_EOC_EXTRA_EVIDENCE.get(
                    (inventory, selector), []
                )
            ),
        }
    planned_target = EXPLICIT_PLANNED_EOC.get((inventory, selector))
    if planned_target:
        return {
            "inventory": inventory,
            "selector": selector,
            "target_kind": "shared_service",
            "target": planned_target,
            "status": "planned",
            "legacy_dependency": "public_legacy",
            "evidence": (
                legacy_evidence(inventory, entry) +
                EXPLICIT_PLANNED_EOC_EXTRA_EVIDENCE.get(
                    (inventory, selector), []
                )
            ),
        }
    primitive_target = EXPLICIT_PRIMITIVE_EOC.get((inventory, selector))
    if primitive_target:
        return {
            "inventory": inventory,
            "selector": selector,
            "target_kind": "shared_service",
            "target": primitive_target,
            "status": "primitive_available_unverified",
            "legacy_dependency": "none",
            "evidence": (
                NATIVE_PRIMITIVE_EVIDENCE +
                EXPLICIT_PRIMITIVE_EOC_EXTRA_EVIDENCE.get(
                    (inventory, selector), []
                )
            ),
        }
    if selector in CONTROL_FLOW:
        return {
            "inventory": inventory,
            "selector": selector,
            "target_kind": "not_applicable",
            "target": "native-lua-control-flow",
            "status": "reviewed_not_applicable",
            "legacy_dependency": "none",
            "evidence": legacy_evidence(inventory, entry),
        }
    domain = service_for(selector)
    if domain in NATIVE_PRIMITIVE_DOMAINS:
        return {
            "inventory": inventory,
            "selector": selector,
            "target_kind": "shared_service",
            "target": f"services.{domain}",
            "status": "primitive_available_unverified",
            "legacy_dependency": "none",
            "evidence": NATIVE_PRIMITIVE_EVIDENCE,
        }
    return {
        "inventory": inventory,
        "selector": selector,
        "target_kind": "shared_service",
        "target": f"services.{domain}",
        "status": "planned",
        "legacy_dependency": "public_legacy",
        "evidence": legacy_evidence(inventory, entry),
    }


def build_ledger() -> dict:
    entries: list[dict] = []
    sources: list[dict] = []
    for inventory, (path, selector_field) in INVENTORIES.items():
        document = json.loads(path.read_text(encoding="utf-8"))
        source_entries = document["entries"]
        sources.append(
            {
                "id": inventory,
                "path": path.relative_to(ROOT).as_posix(),
                "selector": selector_field,
                "source_fingerprint": document["source"][
                    "source_fingerprint"
                ],
                "entry_count": len(source_entries),
            }
        )
        for entry in source_entries:
            selector = entry[selector_field]
            ledger_entry = disposition(inventory, selector, entry)
            ledger_entry["evidence"] = normalize_evidence(
                inventory, ledger_entry["evidence"]
            )
            ledger_entry["verification"] = (
                "final_semantic_gate"
                if ledger_entry["status"] in {
                    "implemented_verified",
                    "bounded_implemented_verified",
                }
                else (
                    "source_only"
                    if ledger_entry["status"] in {
                        "implemented_unverified",
                        "bounded_implemented_unverified",
                        "primitive_available_unverified",
                    }
                    else "not_run"
                )
            )
            entries.append(ledger_entry)
    entries.sort(key=lambda value: (value["inventory"], value["selector"]))
    return {
        "$schema": "lua-first-replacement-ledger.schema.json",
        "schema_version": 2,
        "kind": "lua_first_replacement_ledger",
        "contract": (
            "Every checked legacy selector appears exactly once. Planned "
            "entries are migration work, not shipped Platform APIs. Bounded "
            "entries cover named real shapes without claiming full selector "
            "parity. "
            "Primitive-available entries have native composition building "
            "blocks but are not claims of selector-level parity. "
            "Verified entries are reserved for the final semantic gate and "
            "must carry native behavior plus real JSON/EOC evidence."
        ),
        "migration_todo_policy": migration_todo_policy(),
        "sources": sources,
        "summary": {
            "total": len(entries),
            "implemented_verified": sum(
                entry["status"] == "implemented_verified"
                for entry in entries
            ),
            "implemented_unverified": sum(
                entry["status"] == "implemented_unverified"
                for entry in entries
            ),
            "bounded_implemented_verified": sum(
                entry["status"] == "bounded_implemented_verified"
                for entry in entries
            ),
            "bounded_implemented_unverified": sum(
                entry["status"] == "bounded_implemented_unverified"
                for entry in entries
            ),
            "primitive_available_unverified": sum(
                entry["status"] == "primitive_available_unverified"
                for entry in entries
            ),
            "planned": sum(entry["status"] == "planned" for entry in entries),
            "private_adapter": sum(
                entry["status"] == "private_adapter" for entry in entries
            ),
            "reviewed_not_applicable": sum(
                entry["status"] == "reviewed_not_applicable"
                for entry in entries
            ),
        },
        "entries": entries,
    }


def render(ledger: dict) -> str:
    return yaml.safe_dump(
        ledger, sort_keys=False, allow_unicode=True, width=100
    )


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    expected = render(build_ledger())
    if args.check:
        if (
            not OUTPUT.exists() or
            OUTPUT.read_text(encoding="utf-8") != expected
        ):
            print(f"stale generated ledger: {OUTPUT.relative_to(ROOT)}")
            return 1
        return 0
    OUTPUT.write_text(expected, encoding="utf-8")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
