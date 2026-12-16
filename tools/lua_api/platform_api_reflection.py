#!/usr/bin/env python3
"""Dual-source method-level reflection audit for Lua Platform v1."""

from __future__ import annotations

import re
from collections import defaultdict
from pathlib import Path


REPOSITORY_ROOT = Path(__file__).resolve().parents[2]
DEFAULT_DECLARATIONS = REPOSITORY_ROOT / "data/lua/types/ccb_platform_v1.d.lua"
LUA_PLATFORM_REL = Path("src/scripting/lua_platform")

CLASS_RE = re.compile(
    r"^---@class\s+([A-Za-z_][A-Za-z0-9_]*)"
    r"(?:\s*:\s*([A-Za-z_][A-Za-z0-9_]*))?"
)
FIELD_RE = re.compile(
    r"^---@field\s+([A-Za-z_][A-Za-z0-9_]*)(\??)\s+(.+)$"
)
FN_RE = re.compile(
    r"^function\s+([A-Za-z_][A-Za-z0-9_]*)([.:])"
    r"([A-Za-z_][A-Za-z0-9_]*)\s*\(([^)]*)\)"
)
SET_FN_RE = re.compile(
    r'([A-Za-z_][A-Za-z0-9_]*)\s*\.\s*set_function\s*\(\s*"([^"]+)"'
)

VALUE_LEAF_CLASSES = frozenset(
    {
        "GameHandle",
        "GameId",
        "GameEnum",
        "PointCoord",
        "TripointCoord",
        "TimeDuration",
        "TimePoint",
        "ModDefinition",
    }
)

FILE_VAR_TO_PATH: dict[tuple[str, str], str] = {
    ("lua_platform_loader.cpp", "ccb"): "ccb",
    ("lua_platform_loader.cpp", "content"): "ccb.content",
    ("lua_platform_runtime.cpp", "content"): "ccb.content",
    ("lua_platform_content_items.cpp", "content"): "ccb.content",
    ("lua_platform_content_presentation.cpp", "content"): "ccb.content",
    ("lua_platform_content_text.cpp", "content"): "ccb.content",
    ("lua_platform_content_character.cpp", "content"): "ccb.content",
    ("lua_platform_content_worldgen.cpp", "content"): "ccb.content",
    ("lua_platform_world_content.cpp", "content"): "ccb.content",
    ("content_character/install_abilities.cpp", "content"): "ccb.content",
    ("content_character/install_combat.cpp", "content"): "ccb.content",
    ("content_character/install_professions.cpp", "content"): "ccb.content",
    ("content_creatures/install_builders.cpp", "content"): "ccb.content",
    ("world_content/register_npcs_factions.cpp", "content"): "ccb.content",
    ("world_content/register_overmap_special.cpp", "content"): "ccb.content",
    ("world_content/register_vehicle_parts.cpp", "content"): "ccb.content",
    ("world_content/register_vehicles.cpp", "content"): "ccb.content",
    ("loader/ordered_data.cpp", "content"): "ccb.content",
    ("loader/static_dialogue_rules.cpp", "predicates"): (
        "ccb.content.dialogue_predicates"
    ),
    ("loader/static_dialogue_rules.cpp", "actions"): (
        "ccb.content.dialogue_actions"
    ),
    ("loader/static_regions_misc.cpp", "predicates"): (
        "ccb.content.widget_conditions"
    ),
    ("lua_platform_runtime_hooks.cpp", "runtime_api"): "ccb.runtime",
    ("hook_registry_api.cpp", "runtime_api"): "ccb.runtime",
    ("hook_registry_api.cpp", "native"): "ccb._hooks_native",
    ("lua_platform_runtime_dialogue.cpp", "dialogue_api"): "ccb.dialogue",
    ("lua_platform_runtime_dialogue.cpp", "presentation"): "ccb.presentation",
    ("lua_platform_runtime_lifecycle.cpp", "tasks"): "ccb.tasks",
    ("lua_platform_runtime_lifecycle.cpp", "scope"): "__STATE_SCOPE__",
    ("lua_platform_snapshots.cpp", "services"): "ccb.services",
    ("rt_services/install_core.cpp", "services"): "ccb.services",
    ("rt_services/install_core.cpp", "mapgen"): "ccb.services.mapgen",
    ("rt_services/install_core.cpp", "tileset"): "ccb.services.tileset",
    ("lua_platform_achievements.cpp", "achievements"): (
        "ccb.services.achievements"
    ),
    ("rt_services/install_world_extras.cpp", "achievements"): (
        "ccb.services.achievements"
    ),
    ("lua_platform_activities.cpp", "activities"): "ccb.services.activities",
    ("activities/activities_extended.cpp", "activities"): (
        "ccb.services.activities"
    ),
    ("lua_platform_addictions.cpp", "addictions"): "ccb.services.addictions",
    ("lua_platform_bindings_coords.cpp", "coord_api"): "ccb.services.coords",
    ("lua_platform_bindings_enums.cpp", "enum_api"): "ccb.services.enums",
    ("lua_platform_bindings_serde.cpp", "serde"): "ccb.services.serde",
    ("lua_platform_bindings_values.cpp", "types"): "ccb.services.types",
    ("lua_platform_bindings_values.cpp", "units"): "ccb.services.units",
    ("lua_platform_bindings_values.cpp", "time"): "ccb.services.time",
    ("lua_platform_time.cpp", "time"): "ccb.services.time",
    ("lua_platform_bionics.cpp", "bionics"): "ccb.services.bionics",
    ("rt_services/install_character_extras.cpp", "bionics"): (
        "ccb.services.bionics"
    ),
    ("camps/camps_core.cpp", "camps"): "ccb.services.camps",
    ("camps/camps_expansions.cpp", "expansions"): (
        "ccb.services.camps.expansions"
    ),
    ("camps/camps_resources.cpp", "resources"): "ccb.services.camps.resources",
    ("camps/camps_resources.cpp", "food"): "ccb.services.camps.food",
    ("camps/camps_resources.cpp", "inventory"): "ccb.services.camps.inventory",
    ("camps/camps_tasks_exec.cpp", "tasks"): "ccb.services.camps.tasks",
    ("creatures/creatures_register_character_combat.cpp", "characters"): (
        "ccb.services.characters"
    ),
    ("creatures/creatures_register_character_queries.cpp", "characters"): (
        "ccb.services.characters"
    ),
    ("creatures/creatures_register_creatures.cpp", "creatures"): (
        "ccb.services.creatures"
    ),
    ("creatures/creatures_register_creatures.cpp", "monsters"): (
        "ccb.services.monsters"
    ),
    ("lua_platform_crafting.cpp", "crafting"): "ccb.services.crafting",
    ("lua_platform_crafting.cpp", "recipes"): "ccb.services.recipes",
    ("lua_platform_crafting.cpp", "requirements"): "ccb.services.requirements",
    ("rt_services/install_world_extras.cpp", "recipes"): (
        "ccb.services.recipes"
    ),
    ("lua_platform_effects.cpp", "effects"): "ccb.services.effects",
    ("lua_platform_environment_models.cpp", "models"): (
        "ccb.services.environment_models"
    ),
    ("lua_platform_factions.cpp", "factions"): "ccb.services.factions",
    ("lua_platform_handle.cpp", "handles"): "ccb.services.handles",
    ("lua_platform_hordes.cpp", "hordes"): "ccb.services.hordes",
    ("lua_platform_interaction.cpp", "interaction"): (
        "ccb.services.interaction"
    ),
    ("lua_platform_interaction.cpp", "sound"): "ccb.services.sound",
    ("lua_platform_interaction.cpp", "targeting"): "ccb.services.targeting",
    ("rt_services/install_world_extras.cpp", "platform_sound"): (
        "ccb.services.sound"
    ),
    ("items/items_register.cpp", "equipment"): "ccb.services.equipment",
    ("items/items_register.cpp", "item_categories"): (
        "ccb.services.item_categories"
    ),
    ("items/items_register.cpp", "items"): "ccb.services.items",
    ("items/items_register_inventory.cpp", "inventory"): (
        "ccb.services.inventory"
    ),
    ("rt_services/install_world_extras.cpp", "inventory"): (
        "ccb.services.inventory"
    ),
    ("lua_platform_magic.cpp", "spells"): "ccb.services.spells",
    ("lua_platform_mapgen.cpp", "mapgen"): "ccb.services.mapgen",
    ("lua_platform_martial_arts.cpp", "martial_arts"): (
        "ccb.services.martial_arts"
    ),
    ("rt_services/install_character_extras.cpp", "martial_arts"): (
        "ccb.services.martial_arts"
    ),
    ("lua_platform_missions.cpp", "missions"): "ccb.services.missions",
    ("rt_services/install_character_extras.cpp", "morale"): (
        "ccb.services.morale"
    ),
    ("rt_services/install_character_extras.cpp", "wounds"): (
        "ccb.services.wounds"
    ),
    ("lua_platform_mutations.cpp", "mutations"): "ccb.services.mutations",
    ("lua_platform_needs.cpp", "needs"): "ccb.services.needs",
    ("lua_platform_npc_services.cpp", "npcs"): "ccb.services.npcs",
    ("lua_platform_npc_services.cpp", "dialogue"): (
        "ccb.services.npcs.dialogue"
    ),
    ("lua_platform_npc_services.cpp", "grooming"): (
        "ccb.services.npcs.grooming"
    ),
    ("lua_platform_npc_services.cpp", "medical"): "ccb.services.npcs.medical",
    ("lua_platform_npc_services.cpp", "missions"): (
        "ccb.services.npcs.missions"
    ),
    ("lua_platform_npc_services.cpp", "orders"): "ccb.services.npcs.orders",
    ("lua_platform_npc_services.cpp", "training"): (
        "ccb.services.npcs.training"
    ),
    ("npcs/npcs_ai_rules.cpp", "npcs"): "ccb.services.npcs",
    ("npcs/npcs_dialogue_ui.cpp", "npcs"): "ccb.services.npcs",
    ("npcs/npcs_identity_opinion.cpp", "npcs"): "ccb.services.npcs",
    ("npcs/npcs_queries.cpp", "npcs"): "ccb.services.npcs",
    ("npcs/npcs_relationships.cpp", "npcs"): "ccb.services.npcs",
    ("npcs/npcs_travel_companion.cpp", "npcs"): "ccb.services.npcs",
    ("lua_platform_overmap.cpp", "overmap"): "ccb.services.overmap",
    ("lua_platform_proficiencies.cpp", "proficiencies"): (
        "ccb.services.proficiencies"
    ),
    ("lua_platform_registry.cpp", "definitions"): (
        "ccb.services.registry.definitions"
    ),
    ("lua_platform_registry.cpp", "registry"): "ccb.services.registry",
    ("lua_platform_skills.cpp", "skills"): "ccb.services.skills",
    ("lua_platform_space_models.cpp", "space"): "ccb.services.space",
    ("lua_platform_statistics.cpp", "statistics"): "ccb.services.statistics",
    ("lua_platform_trade.cpp", "trade"): "ccb.services.trade",
    ("lua_platform_variables.cpp", "variables"): "ccb.services.variables",
    ("lua_platform_vehicles.cpp", "vehicles_api"): "ccb.services.vehicles",
    ("lua_platform_vitamins.cpp", "vitamins"): "ccb.services.vitamins",
    ("lua_platform_weather.cpp", "weather"): "ccb.services.weather",
    ("lua_platform_world.cpp", "map_api"): "ccb.services.map",
    ("lua_platform_world.cpp", "world"): "ccb.services.world",
    ("lua_platform_world_info.cpp", "constants"): "ccb.services.constants",
    ("lua_platform_world_info.cpp", "messages"): "ccb.services.messages",
    ("lua_platform_world_info.cpp", "mods"): "ccb.services.mods",
    ("lua_platform_world_info.cpp", "options"): "ccb.services.options",
    ("lua_platform_world_info.cpp", "random"): "ccb.services.random",
    ("lua_platform_world_info.cpp", "safety"): "ccb.services.safety",
    ("lua_platform_world_services.cpp", "relocation"): (
        "ccb.services.relocation"
    ),
    ("world_services/ws_relocation_world.cpp", "relocation"): (
        "ccb.services.relocation"
    ),
    ("world_services/ws_followers.cpp", "followers"): "ccb.services.followers",
    ("world_services/ws_spawns_monsters.cpp", "spawns"): "ccb.services.spawns",
    ("world_services/ws_spawns_npc.cpp", "spawns"): "ccb.services.spawns",
    ("lua_platform_zones.cpp", "zones"): "ccb.services.zones",
    ("rt_services/install_gameplay_events.cpp", "environment"): (
        "ccb.services.gameplay.environment"
    ),
    ("rt_services/install_gameplay_events.cpp", "gameplay_options"): (
        "ccb.services.gameplay.options"
    ),
    ("rt_services/install_gameplay_events.cpp", "mods"): (
        "ccb.services.gameplay.mods"
    ),
    ("rt_services/install_gameplay_events.cpp", "strings"): (
        "ccb.services.gameplay.strings"
    ),
    ("rt_services/install_gameplay_events.cpp", "native_events"): (
        "ccb.services.native_events"
    ),
    ("rt_services/install_text_random.cpp", "lore"): "ccb.services.lore",
    ("rt_services/install_text_random.cpp", "platform_messages"): (
        "ccb.services.messages"
    ),
    ("rt_services/install_text_random.cpp", "progression"): (
        "ccb.services.progression"
    ),
    ("rt_services/install_text_random.cpp", "random"): "ccb.services.random",
    ("rt_services/install_text_random.cpp", "snippets"): (
        "ccb.services.snippets"
    ),
    ("rt_services/install_text_random.cpp", "text_services"): (
        "ccb.services.text"
    ),
}

INTERNAL_CALLBACK_TABLES = frozenset(
    {
        ("hook_dispatch_engine.cpp", "next_holder"),
        ("rt_dialogue/ordered_dialogue.cpp", "methods"),
        ("rt_hooks/combat_handlers.cpp", "payload"),
        ("rt_hooks/creature_behavior_handlers.cpp", "payload"),
        ("rt_hooks/enchantment_inputs.cpp", "meta"),
        ("rt_lifecycle/task_migration.cpp", "holder"),
    }
)


def strip_cpp_comments(text: str) -> str:
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.DOTALL)
    return re.sub(r"//[^\n]*", "", text)


def parse_luals_classes(text: str) -> dict[str, dict[str, object]]:
    """Parse LuaLS classes, base links, fields, and functions."""
    classes: dict[str, dict[str, object]] = {}
    current: str | None = None
    for line in text.splitlines():
        match = CLASS_RE.match(line)
        if match:
            name, base = match.group(1), match.group(2)
            current = name
            entry = classes.setdefault(
                name,
                {"base": base, "fields": {}, "methods": set()},
            )
            if base and entry["base"] is None:
                entry["base"] = base
            continue
        match = FIELD_RE.match(line)
        if match and current:
            fields = classes[current]["fields"]
            assert isinstance(fields, dict)
            fields[match.group(1)] = match.group(3).strip()
            continue
        match = FN_RE.match(line)
        if match:
            owner, method = match.group(1), match.group(3)
            entry = classes.setdefault(
                owner,
                {"base": None, "fields": {}, "methods": set()},
            )
            methods = entry["methods"]
            assert isinstance(methods, set)
            methods.add(method)
    return classes


def resolve_class_members(
    classes: dict[str, dict[str, object]],
    class_name: str,
) -> tuple[dict[str, str], set[str]]:
    """Resolve inherited + own fields and methods for a LuaLS class."""
    fields: dict[str, str] = {}
    methods: set[str] = set()
    chain: list[str] = []
    seen: set[str] = set()
    cursor: str | None = class_name
    while cursor and cursor in classes and cursor not in seen:
        seen.add(cursor)
        chain.append(cursor)
        base = classes[cursor]["base"]
        cursor = str(base) if isinstance(base, str) else None
    for name in reversed(chain):
        entry = classes[name]
        own_fields = entry["fields"]
        own_methods = entry["methods"]
        assert isinstance(own_fields, dict)
        assert isinstance(own_methods, set)
        fields.update(own_fields)
        methods.update(own_methods)
    return fields, methods


def walk_luals_table_functions(
    classes: dict[str, dict[str, object]],
) -> dict[str, set[str]]:
    """Walk CcbPlatformV1 recursively to collect declared ccb.* functions."""
    paths: dict[str, set[str]] = {}

    def visit(prefix: str, class_name: str, depth: int = 0) -> None:
        if depth > 6 or class_name not in classes:
            return
        fields, methods = resolve_class_members(classes, class_name)
        funcs = paths.setdefault(prefix, set())
        funcs.update(methods)
        for fname, ftype_full in fields.items():
            ftype = ftype_full.split()[0].rstrip("?")
            if ftype.startswith("fun("):
                funcs.add(fname)
                continue
            if ftype in classes and ftype not in VALUE_LEAF_CLASSES:
                sub_f, sub_m = resolve_class_members(classes, ftype)
                has_fun = any(v.startswith("fun(") for v in sub_f.values())
                has_nested = any(
                    v.split()[0].rstrip("?") in classes
                    for v in sub_f.values()
                )
                if sub_m or has_fun or has_nested:
                    visit(f"{prefix}.{fname}", ftype, depth + 1)

    visit("ccb", "CcbPlatformV1")
    return paths


def _expand_cpp_macros(
    lp_dir: Path,
    result: dict[str, set[str]],
) -> None:
    creatures_file = lp_dir / "content_creatures/install_builders.cpp"
    if creatures_file.exists():
        txt = strip_cpp_comments(creatures_file.read_text(encoding="utf-8"))
        for m in re.finditer(r'CATA_CREATURES_EDIT\s*\(\s*"([^"]+)"', txt):
            result["ccb.content"].add(m.group(1))

    char_file = lp_dir / "lua_platform_content_character.cpp"
    if char_file.exists():
        txt = strip_cpp_comments(char_file.read_text(encoding="utf-8"))
        for m in re.finditer(r'CATA_CHARACTER_EDIT\s*\(\s*"([^"]+)"', txt):
            result["ccb.content"].add(m.group(1))

    items_file = lp_dir / "lua_platform_content_items.cpp"
    if items_file.exists():
        txt = strip_cpp_comments(items_file.read_text(encoding="utf-8"))
        m_cat = re.search(
            r"#define\s+CI_CATALOG_LIST\s*\(\s*X\s*\)(.*?)\n\n",
            txt,
            re.DOTALL,
        )
        if m_cat:
            for m in re.finditer(
                r'X\s*\(\s*"([^"]+)"\s*,\s*"([^"]+)"', m_cat.group(1)
            ):
                result["ccb.content"].add(m.group(1))
                result["ccb.content"].add(m.group(2))
        for macro in ("CI_CTOR", "CI_STAGE"):
            for m in re.finditer(rf'{macro}\s*\(\s*"([^"]+)"', txt):
                result["ccb.content"].add(m.group(1))

    wg_file = lp_dir / "lua_platform_content_worldgen.cpp"
    if wg_file.exists():
        txt = strip_cpp_comments(wg_file.read_text(encoding="utf-8"))
        m_cat = re.search(
            r"#define\s+WG_CATALOGS\s*\(\s*X\s*\)(.*?)(?:\n\n|#undef)",
            txt,
            re.DOTALL,
        )
        if m_cat:
            for m in re.finditer(
                r'X\s*\(\s*"([^"]+)"\s*,\s*"([^"]+)"', m_cat.group(1)
            ):
                result["ccb.content"].add(m.group(1))
                result["ccb.content"].add(m.group(2))

    macro_file = lp_dir / "rt_core/rt_core_dispatch_macros.h"
    if macro_file.exists():
        txt = strip_cpp_comments(macro_file.read_text(encoding="utf-8"))
        m_edit = re.search(
            r"#define\s+RT_EDIT_CATS\s*\(\s*M\s*\)"
            r"(.*?)\n#define\s+RT_STD_CATS",
            txt,
            re.DOTALL,
        )
        if m_edit:
            for m in re.finditer(
                r'M\s*\(\s*"([^"]+)"\s*,\s*"([^"]+)"', m_edit.group(1)
            ):
                result["ccb.content"].add(m.group(1))
                result["ccb.content"].add(m.group(2))
        m_std = re.search(
            r"#define\s+RT_STD_CATS\s*\(\s*M\s*\)(.*?)(?:\n\n|\Z)",
            txt,
            re.DOTALL,
        )
        if m_std:
            for m in re.finditer(r'M\s*\(\s*"([^"]+)"', m_std.group(1)):
                result["ccb.content"].add(m.group(1))

    rt_file = lp_dir / "lua_platform_runtime.cpp"
    if rt_file.exists():
        txt = strip_cpp_comments(rt_file.read_text(encoding="utf-8"))
        for helper in ("bind_ctor", "bind_op"):
            for m in re.finditer(rf'{helper}\s*\(\s*"([^"]+)"', txt):
                result["ccb.content"].add(m.group(1))
        for shop in (
            "ShopkeeperBlacklist",
            "ShopkeeperWhitelist",
            "ShopkeeperConsumptionRates",
        ):
            if f'"{shop}"' in txt:
                result["ccb.content"].add(shop)

    om_special = lp_dir / "world_content/register_overmap_special.cpp"
    if om_special.exists():
        txt = strip_cpp_comments(om_special.read_text(encoding="utf-8"))
        if '"CityBuilding"' in txt:
            result["ccb.content"].add("CityBuilding")

    coords_parts: list[str] = []
    for rel in (
        "coords/coords_internal.h",
        "lua_platform_bindings_coords.cpp",
    ):
        path = lp_dir / rel
        if path.exists():
            coords_parts.append(
                strip_cpp_comments(path.read_text(encoding="utf-8"))
            )
    coords_src = "\n".join(coords_parts)
    for m in re.finditer(
        r'\{\s*"([a-z0-9_]+)"\s*,\s*coords::origin::', coords_src
    ):
        kind = m.group(1)
        result["ccb.services.coords"].add(f"point_{kind}")
        result["ccb.services.coords"].add(f"tripoint_{kind}")


def extract_cpp_table_functions(
    repo_root: Path = REPOSITORY_ROOT,
) -> tuple[dict[str, set[str]], list[str]]:
    """Extract every exported C++ ccb.* table function and unmapped sites."""
    lp_dir = repo_root / LUA_PLATFORM_REL
    result: dict[str, set[str]] = defaultdict(set)
    unmapped: list[str] = []
    for path in sorted(lp_dir.rglob("*.cpp")):
        if "obj-lua" in path.parts:
            continue
        rel = path.relative_to(lp_dir).as_posix()
        txt = strip_cpp_comments(
            path.read_text(encoding="utf-8", errors="replace")
        )
        for match in SET_FN_RE.finditer(txt):
            obj, fname = match.group(1), match.group(2)
            if (rel, obj) in INTERNAL_CALLBACK_TABLES:
                continue
            target = FILE_VAR_TO_PATH.get((rel, obj))
            if not target:
                line = txt.count("\n", 0, match.start()) + 1
                unmapped.append(f"{rel}:{line}:{obj}.{fname}")
                continue
            if target == "__STATE_SCOPE__":
                result["ccb.state.character"].add(fname)
                result["ccb.state.world"].add(fname)
            else:
                result[target].add(fname)
    _expand_cpp_macros(lp_dir, result)
    return dict(result), sorted(unmapped)


def _extract_native_usertype_members(
    native_inventory: dict[str, object],
) -> dict[str, set[str]]:
    roots = native_inventory.get("export_roots")
    if not isinstance(roots, list):
        return {}
    output: dict[str, set[str]] = {}
    for root in roots:
        if not isinstance(root, dict):
            continue
        lua_name = root.get("lua_name")
        if not isinstance(lua_name, str) or not lua_name:
            continue
        members: set[str] = set()
        disp = root.get("member_disposition")
        if isinstance(disp, dict) and isinstance(disp.get("members"), list):
            for item in disp["members"]:
                if not isinstance(item, dict):
                    continue
                if item.get("disposition") != "bound":
                    continue
                accesses = item.get("lua_access")
                if not isinstance(accesses, list):
                    continue
                for access in accesses:
                    if not isinstance(access, str):
                        continue
                    prefix = f"{lua_name}."
                    if access.startswith(prefix):
                        member = access[len(prefix):]
                        if member and not member.startswith("__"):
                            members.add(member)
        output[lua_name] = members
    return output


def audit_usertype_member_parity(
    classes: dict[str, dict[str, object]],
    native_inventory: dict[str, object],
) -> dict[str, object]:
    """Compare bound native export_root members against LuaLS class members."""
    native_members = _extract_native_usertype_members(native_inventory)
    missing: list[str] = []
    ghost: list[str] = []
    native_count = 0
    declared_count = 0
    for root_name in sorted(native_members):
        expected = native_members[root_name]
        native_count += len(expected)
        if root_name not in classes:
            for member in sorted(expected):
                missing.append(f"{root_name}.{member}")
            continue
        fields, methods = resolve_class_members(classes, root_name)
        declared = {
            name
            for name in (set(fields) | methods)
            if not name.startswith("__")
        }
        declared_count += len(declared)
        for member in sorted(expected - declared):
            missing.append(f"{root_name}.{member}")
        if expected:
            for member in sorted(declared - expected):
                ghost.append(f"{root_name}.{member}")
    return {
        "native_usertype_member_count": native_count,
        "declared_usertype_member_count": declared_count,
        "missing_usertype_members": missing,
        "ghost_usertype_members": ghost,
    }


def audit_method_parity(
    declarations_path: Path = DEFAULT_DECLARATIONS,
    native_inventory: dict[str, object] | None = None,
    repo_root: Path = REPOSITORY_ROOT,
) -> dict[str, object]:
    """Run full method-level & usertype-member parity check."""
    classes = parse_luals_classes(
        declarations_path.read_text(encoding="utf-8")
    )
    luals_tables = walk_luals_table_functions(classes)
    cpp_tables, unmapped = extract_cpp_table_functions(repo_root)

    missing_fns: list[str] = []
    ghost_fns: list[str] = []
    native_fn_count = 0
    declared_fn_count = 0
    for path in sorted(set(cpp_tables) | set(luals_tables)):
        cpp_fns = cpp_tables.get(path, set())
        luals_fns = luals_tables.get(path, set())
        native_fn_count += len(cpp_fns)
        declared_fn_count += len(luals_fns)
        for fn in sorted(cpp_fns - luals_fns):
            missing_fns.append(f"{path}.{fn}")
        for fn in sorted(luals_fns - cpp_fns):
            ghost_fns.append(f"{path}.{fn}")

    usertype_summary = audit_usertype_member_parity(
        classes, native_inventory or {}
    )
    synchronized = (
        not missing_fns
        and not ghost_fns
        and not unmapped
        and not usertype_summary["missing_usertype_members"]
        and not usertype_summary["ghost_usertype_members"]
    )
    return {
        "native_table_function_count": native_fn_count,
        "declared_table_function_count": declared_fn_count,
        "missing_table_functions": missing_fns,
        "ghost_table_functions": ghost_fns,
        "native_usertype_member_count": usertype_summary[
            "native_usertype_member_count"
        ],
        "declared_usertype_member_count": usertype_summary[
            "declared_usertype_member_count"
        ],
        "missing_usertype_members": usertype_summary[
            "missing_usertype_members"
        ],
        "ghost_usertype_members": usertype_summary["ghost_usertype_members"],
        "unmapped_native_registrations": unmapped,
        "synchronized": synchronized,
    }


def synthetic_method_parity(
    contract: dict[str, object],
    native_inventory: dict[str, object],
) -> dict[str, object]:
    """Compute usertype member parity for synthetic contract fixtures."""
    luals = contract.get("lua_luals")
    classes: dict[str, dict[str, object]] = {}
    if isinstance(luals, dict) and isinstance(luals.get("classes"), list):
        for entry in luals["classes"]:
            if not isinstance(entry, dict):
                continue
            name = entry.get("name")
            if not isinstance(name, str) or not name:
                continue
            fields = {
                str(f["name"]): str(f.get("type", ""))
                for f in entry.get("fields", [])
                if isinstance(f, dict) and isinstance(f.get("name"), str)
            }
            methods = {
                str(m["name"])
                for m in entry.get("methods", [])
                if isinstance(m, dict) and isinstance(m.get("name"), str)
            }
            classes[name] = {
                "base": entry.get("base"),
                "fields": fields,
                "methods": methods,
            }
    usertype = audit_usertype_member_parity(classes, native_inventory)
    synchronized = (
        not usertype["missing_usertype_members"]
        and not usertype["ghost_usertype_members"]
    )
    return {
        "native_table_function_count": 0,
        "declared_table_function_count": 0,
        "missing_table_functions": [],
        "ghost_table_functions": [],
        "native_usertype_member_count": usertype[
            "native_usertype_member_count"
        ],
        "declared_usertype_member_count": usertype[
            "declared_usertype_member_count"
        ],
        "missing_usertype_members": usertype["missing_usertype_members"],
        "ghost_usertype_members": usertype["ghost_usertype_members"],
        "unmapped_native_registrations": [],
        "synchronized": synchronized,
    }
