#!/usr/bin/env python3
"""Idempotently apply master PR #1352 and #1410 EOC/dialogue deltas.

Usage:
    python3 tools/agent/apply_master_eoc_deltas.py --dry-run
    python3 tools/agent/apply_master_eoc_deltas.py --check
    python3 tools/agent/apply_master_eoc_deltas.py --apply
"""

from __future__ import annotations

import argparse
from dataclasses import dataclass
from pathlib import Path
import re
import sys
from typing import Callable, Optional


HANDLER_HDR_RE = re.compile(r'^    (?:COND|EOC)\["([^"]+)"\] = function\(')
END_FILE_RE = re.compile(r"^end\s*$")
TOP_HANDLER_RE = re.compile(r'^ccb\.runtime\.handler\("([^"]+)", function\(')
INIT_GLOB_RE = re.compile(
    r'^    if not ccb\.state\.world\.get\("eoc_glob_started:([^"]+)"\)'
    r" then$"
)
CONTENT_START_RE = re.compile(r"^content\.add\(content\.[A-Za-z0-9_]+\s*\{")
CONTENT_ID_RE = re.compile(r'\bid\s*=\s*"([^"]+)"')
SNIPPET_CAT_RE = re.compile(
    r"^\s*local\s+category\s*=\s*ccb\.content\.SnippetCategory\s*"
    r'\{\s*id\s*=\s*"([^"]+)"'
)
RUN_EOC_CALL_RE = re.compile(r'^\s*H\.run_eoc\("([^"]+)",\s*ctx')

OBSOLETE_FILES = (
    "data/json/monsters/singularities.data.lua",
    "data/mods/Xedra_Evolved/eocs/eater_eocs.json",
    "data/mods/No_Hope/eocs/eocs.json",
    "data/mods/innawood/monsters/singularities.json",
)

BANISH_TARGET_BLOCK = (
    '    EOC["EOC_BANISH_TARGET_MONSTER"] = function(ctx)\n'
    "    do local _a = H.npc(ctx); if _a then "
    "local cs = H.creature_snap(_a); "
    'H.eoc_cast_spell(_a, "SPELL_BANISH_SELF", '
    "(cs and cs.kind == 'monster'), nil) end end\n"
    "    return true\n"
    "    end\n"
)

ANATHEMA_OLD_CALL = '        H.run_eoc("EOC_KILL_SHADOW", ctx, nil, nil, nil)'
ANATHEMA_NEW_CALL = (
    '        do local _vp = H.get_tripoint_var("global", nil, ctx, '
    '"Vampire_Anathema"); local _m = nil; if _vp then '
    "local _mr = services.monsters.nearby(_vp, 0, "
    '{ H.safe_id("monster", "mon_vampire_anathema") }); '
    "_m = _mr.ok and _mr.value and _mr.value[1] or nil end; "
    'H.run_eoc("EOC_BANISH_TARGET_MONSTER", ctx, nil, nil, _m) end'
)

HANDLER_REMOVE_SPECS: list[tuple[str, frozenset[str], str]] = [
    (
        "data/mods/dda/eoc_handlers_10.lua",
        frozenset(
            {
                "EOC_LIEUTENANT_DRAIN_LIFE_TERRAIN",
                "EOC_LIEUTENANT_ACTIVATE_SHADOW",
                "EOC_SHADOW_SPAWN_CONDITIONS_SHOULD_SPAWN",
                "EOC_SHADOW_SPAWN_CONDITIONS_CAN_SPAWN",
                "EOC_SHADOW_SPAWN_CONDITIONS_VALID_LOCATION",
                "EOC_SHADOW_SPAWN_CONDITIONS_XE_EFFECTS",
                "EOC_SHADOW_SPAWN_CONDITIONS",
                "EOC_LIEUTENANT_SPAWN_SHADOW",
                "EOC_LIEUTENANT_SPAWN_SHADOW_PREP",
                "EOC_LIEUTENANT_SPAWN_SHADOW_NOW",
            }
        ),
        "dda_h10 shadow EOCs",
    ),
    (
        "data/mods/dda/eoc_handlers_11.lua",
        frozenset(
            {
                "EOC_LIEUTENANT_SHADOW_WARN",
                "EOC_LIEUTENANT_SPAWN_SHADOW_MESSAGE",
                "EOC_KILL_SHADOW",
                "EOC_LIEUTENANT_SHADOW_WITHDRAWS_FOR_NOW",
                "EOC_LIEUTENANT_SHADOW_CHECK_POS",
                "EOC_LIEUTENANT_SHADOW_CATCHUP",
                "EOC_SINGULARITY_RECLAIMER_SETUP",
                "EOC_SINGULARITY_RECLAIMER_CHECK_KILL_AMOUNT",
                "EOC_SINGULARITY_RECLAIMER_APPEAR",
                "EOC_SINGULARITY_RECLAIMER_APPEAR_NEARBY",
                "EOC_SINGULARITY_RECLAIMER_APPEAR_FAIL",
                "EOC_RECLAIMER_WITHDRAWS_FOR_NOW",
                "EOC_SINGULARITY_RECLAIMER_LOWER_KILL_AMOUNT",
                "EOC_SINGULARITY_RECLAIMER_RESET_SPAWN",
                "EOC_RECLAIMER_CREATE_SPAWN_TRUE",
                "EOC_RECLAIMER_CREATE_SPAWN",
            }
        ),
        "dda_h11 shadow/reclaimer EOCs",
    ),
    (
        "data/mods/MindOverMatter/eoc_handlers_04.lua",
        frozenset(
            {
                "EOC_LIEUTENANT_SPAWN_SHADOW_PREMONITION",
                "EOC_LIEUTENANT_SPAWN_SHADOW_PREP",
            }
        ),
        "MoM premonition shadow EOCs",
    ),
    (
        "data/mods/No_Hope/eoc_handlers_01.lua",
        frozenset(
            {
                "EOC_SHADOW_SPAWN_CONDITIONS_VALID_LOCATION",
                "EOC_LIEUTENANT_SPAWN_SHADOW",
            }
        ),
        "No_Hope shadow EOCs",
    ),
    (
        "data/mods/aftershock_exoplanet/eoc_handlers_03.lua",
        frozenset(
            {
                "EOC_LIEUTENANT_SPAWN_SHADOW",
            }
        ),
        "aftershock shadow EOC",
    ),
    (
        "data/mods/innawood/eoc_handlers_01.lua",
        frozenset(
            {
                "EOC_LIEUTENANT_ACTIVATE_SHADOW",
                "EOC_LIEUTENANT_SHADOW_WARN",
            }
        ),
        "innawood shadow EOCs",
    ),
    (
        "data/mods/Xedra_Evolved/eoc_handlers_01.lua",
        frozenset(
            {
                "EOC_LIEUTENANT_SPAWN_SHADOW_MESSAGE",
            }
        ),
        "Xedra shadow spawn message",
    ),
]

RUNTIME_REMOVE_SPECS: list[tuple[str, frozenset[str], frozenset[str]]] = [
    (
        "data/mods/dda/eoc_runtime.lua",
        frozenset(
            {
                "EOC_LIEUTENANT_ACTIVATE_SHADOW",
                "EOC_LIEUTENANT_SPAWN_SHADOW",
                "EOC_LIEUTENANT_SHADOW_WITHDRAWS_FOR_NOW",
                "EOC_LIEUTENANT_SHADOW_CHECK_POS",
                "EOC_RECLAIMER_WITHDRAWS_FOR_NOW",
                "EOC_SINGULARITY_RECLAIMER_LOWER_KILL_AMOUNT",
                "EOC_SINGULARITY_RECLAIMER_RESET_SPAWN",
            }
        ),
        frozenset(
            {
                "EOC_SINGULARITY_RECLAIMER_CHECK_KILL_AMOUNT",
                "EOC_SINGULARITY_RECLAIMER_SETUP",
            }
        ),
    ),
    (
        "data/mods/No_Hope/eoc_runtime.lua",
        frozenset({"EOC_LIEUTENANT_SPAWN_SHADOW"}),
        frozenset(),
    ),
    (
        "data/mods/aftershock_exoplanet/eoc_runtime.lua",
        frozenset({"EOC_LIEUTENANT_SPAWN_SHADOW"}),
        frozenset(),
    ),
    (
        "data/mods/innawood/eoc_runtime.lua",
        frozenset({"EOC_LIEUTENANT_ACTIVATE_SHADOW"}),
        frozenset(),
    ),
    (
        "data/mods/Xedra_Evolved/eoc_runtime.lua",
        frozenset({"EOC_LIEUTENANT_SHADOW_WITHDRAWS_FOR_NOW"}),
        frozenset(),
    ),
]

TOP_HANDLER_REMOVE_SPECS: list[tuple[str, frozenset[str], str]] = [
    (
        "data/mods/dda/eoc_spells.lua",
        frozenset(
            {
                "w16b_sp_imp_dda_dfa1f5d72601",
                "w16b_sp_imp_dda_4b201e0f6068",
            }
        ),
        "singularity spell impact handler(s)",
    ),
    (
        "data/mods/dda/monster_attack_predicates.lua",
        frozenset(
            {
                "allow_lieutenant_shadow_ltnt_illuminate_you",
                "allow_lieutenant_shadow_ltnt_life_drain",
                "allow_singularity_reclaimer_mon_singularity_reclaimer_summon_"
                "1",
                "allow_singularity_reclaimer_mon_singularity_reclaimer_summon_"
                "2",
                "allow_singularity_reclaimer_mon_singularity_reclaimer_summon_"
                "3",
                "allow_singularity_reclaimer_mon_singularity_reclaimer_summon_"
                "4",
                "allow_singularity_reclaimer_mon_singularity_reclaimer_summon_"
                "5",
                "allow_singularity_reclaimer_mon_singularity_reclaimer_summon_"
                "6",
            }
        ),
        "singularity attack predicate(s)",
    ),
]

CONTENT_REMOVE_SPECS: list[tuple[str, frozenset[str], Optional[str], str]] = [
    (
        "data/mods/dda/native_effects.lua",
        frozenset({"Shadow_Reveal"}),
        None,
        "Shadow_Reveal",
    ),
    (
        "data/mods/dda/effect_enchantments.lua",
        frozenset({"INLINE_ENCH_Shadow_Reveal_0"}),
        None,
        "INLINE_ENCH_Shadow_Reveal_0",
    ),
    (
        "data/mods/dda/terrain_transforms.lua",
        frozenset({"ltnt_grass_drain", "ltnt_tree_drain"}),
        "-- Yes this is a giant list of terrain.",
        "ltnt_*_drain transform(s)",
    ),
    (
        "data/mods/dda/monster_groups.lua",
        frozenset({"GROUP_AMALGAMATIONS_SPAWNED"}),
        None,
        "GROUP_AMALGAMATIONS_SPAWNED",
    ),
]

DDA_SNIPPET_IDS = frozenset(
    {
        "Shadow_Warnings_Snippets_early",
        "Shadow_Warnings_Snippets_late",
        "Reclaimer_Warnings_Snippets",
    }
)

XEDRA_H04_REMOVE = frozenset(
    {
        "EOC_LIEUTENANT_SPAWN_SHADOW_NOW",
        "EOC_SHADOW_SPAWN_CONDITIONS_XE_EFFECTS",
        "EOC_LIEUTENANT_SHADOW_WITHDRAWS_FOR_NOW",
    }
)


@dataclass
class DeltaOutcome:
    """Result of evaluating or applying a single delta target."""

    rel_path: str
    status: str  # "pending", "applied", "updated", "deleted", "error"
    detail: str
    new_text: Optional[str] = None
    delete_target: bool = False


def strip_eoc_handler_blocks(
    text: str, ids: frozenset[str]
) -> tuple[str, set[str]]:
    """Remove COND[id]/EOC[id] top-level functions from handler files."""
    out: list[str] = []
    skipping = False
    removed: set[str] = set()
    for line in text.splitlines(keepends=True):
        m = HANDLER_HDR_RE.match(line)
        if m:
            eid = m.group(1)
            skipping = eid in ids
            if skipping:
                removed.add(eid)
                continue
        elif END_FILE_RE.match(line):
            skipping = False
        if not skipping:
            out.append(line)
    return "".join(out), removed


def strip_top_runtime_handlers(
    text: str, handler_names: frozenset[str]
) -> tuple[str, set[str]]:
    """Remove top-level `ccb.runtime.handler(name, ... end)` blocks."""
    lines = text.splitlines(keepends=True)
    out: list[str] = []
    removed: set[str] = set()
    i = 0
    n = len(lines)
    while i < n:
        m = TOP_HANDLER_RE.match(lines[i])
        if m and m.group(1) in handler_names:
            j = i + 1
            while j < n and not lines[j].startswith("end)"):
                j += 1
            if j < n:
                j += 1
            if (
                j < n and
                lines[j].strip() == "" and
                out and
                (out[-1].strip() == "")
            ):
                j += 1
            removed.add(m.group(1))
            i = j
            continue
        out.append(lines[i])
        i += 1
    return "".join(out), removed


def strip_init_glob_blocks(
    text: str, glob_ids: frozenset[str]
) -> tuple[str, set[str]]:
    """Remove `if not ccb.state.world.get('eoc_glob_started:...')` blocks."""
    lines = text.splitlines(keepends=True)
    out: list[str] = []
    removed: set[str] = set()
    i = 0
    n = len(lines)
    while i < n:
        m = INIT_GLOB_RE.match(lines[i].rstrip("\r\n"))
        if m and m.group(1) in glob_ids:
            j = i + 1
            while j < n and lines[j].rstrip("\r\n") != "    end":
                j += 1
            if j < n:
                j += 1
            removed.add(m.group(1))
            i = j
            continue
        out.append(lines[i])
        i += 1
    return "".join(out), removed


def strip_event_eoc_calls(
    text: str, call_ids: frozenset[str]
) -> tuple[str, set[str]]:
    """Remove `H.run_eoc(id, ctx)` lines and empty `eoc_ev:*` listeners."""
    lines = text.splitlines(keepends=True)
    out: list[str] = []
    removed_calls: set[str] = set()
    dropped_listeners: set[str] = set()
    i = 0
    n = len(lines)
    while i < n:
        m = TOP_HANDLER_RE.match(lines[i])
        if m and m.group(1).startswith("eoc_ev:"):
            ev_name = m.group(1)
            j = i + 1
            block = [lines[i]]
            had_match = False
            remaining_calls = 0
            while j < n:
                cm = RUN_EOC_CALL_RE.match(lines[j])
                if cm and cm.group(1) in call_ids:
                    removed_calls.add(cm.group(1))
                    had_match = True
                    j += 1
                    continue
                if cm:
                    remaining_calls += 1
                block.append(lines[j])
                if lines[j].startswith("end)"):
                    j += 1
                    break
                j += 1
            if had_match and remaining_calls == 0:
                dropped_listeners.add(ev_name)
                if (
                    j < n and
                    f'"{ev_name}"' in lines[j] and
                    ("ccb.runtime.on(" in lines[j])
                ):
                    j += 1
            else:
                out.extend(block)
            i = j
            continue
        out.append(lines[i])
        i += 1
    result = "".join(out)
    for ev_name in dropped_listeners:
        pat = re.compile(
            rf'^ccb\.runtime\.on\([^,]+,\s*"{re.escape(ev_name)}"\)\r?\n',
            re.M,
        )
        result = pat.sub("", result)
    return result, removed_calls


def strip_content_add_blocks(
    text: str,
    ids: frozenset[str],
    drop_preceding_comment: Optional[str] = None,
) -> tuple[str, set[str]]:
    """Remove `content.add(content.X { id = ... })` top-level calls."""
    lines = text.splitlines(keepends=True)
    out: list[str] = []
    removed: set[str] = set()
    i = 0
    n = len(lines)
    while i < n:
        if CONTENT_START_RE.match(lines[i]):
            depth = 0
            j = i
            while j < n:
                depth += lines[j].count("(") - lines[j].count(")")
                j += 1
                if depth <= 0:
                    break
            block_text = "".join(lines[i:j])
            idm = CONTENT_ID_RE.search(block_text)
            if idm and idm.group(1) in ids:
                if (
                    drop_preceding_comment is not None and
                    out and
                    out[-1].strip() == drop_preceding_comment.strip()
                ):
                    out.pop()
                if j < n and lines[j].strip() == "":
                    j += 1
                removed.add(idm.group(1))
                i = j
                continue
        out.append(lines[i])
        i += 1
    return "".join(out), removed


def strip_snippet_categories(
    text: str, ids: frozenset[str]
) -> tuple[str, set[str]]:
    """Remove `do ... SnippetCategory { id = ... } ... end` blocks."""
    lines = text.splitlines(keepends=True)
    out: list[str] = []
    removed: set[str] = set()
    i = 0
    n = len(lines)
    while i < n:
        if lines[i].rstrip("\r\n") == "do" and i + 1 < n:
            m = SNIPPET_CAT_RE.match(lines[i + 1])
            if m and m.group(1) in ids:
                j = i + 1
                while j < n and lines[j].rstrip("\r\n") != "end":
                    j += 1
                if j < n:
                    j += 1
                if j < n and lines[j].strip() == "":
                    j += 1
                removed.add(m.group(1))
                i = j
                continue
        out.append(lines[i])
        i += 1
    return "".join(out), removed


def _handler_remove_only(
    rel_path: str, ids: frozenset[str], label: str
) -> Callable[[str], DeltaOutcome]:
    def _transform(text: str) -> DeltaOutcome:
        updated, removed = strip_eoc_handler_blocks(text, ids)
        if not removed:
            return DeltaOutcome(rel_path, "applied", f"{label} absent")
        return DeltaOutcome(
            rel_path,
            "pending",
            f"remove {len(removed)} handler(s): {', '.join(sorted(removed))}",
            new_text=updated,
        )

    return _transform


def _runtime_glob_remove(
    rel_path: str, glob_ids: frozenset[str], ev_calls: frozenset[str]
) -> Callable[[str], DeltaOutcome]:
    handler_names = frozenset(f"eoc_glob:{gid}" for gid in glob_ids)

    def _transform(text: str) -> DeltaOutcome:
        cur, rem_h = strip_top_runtime_handlers(text, handler_names)
        cur, rem_i = strip_init_glob_blocks(cur, glob_ids)
        rem_e: set[str] = set()
        if ev_calls:
            cur, rem_e = strip_event_eoc_calls(cur, ev_calls)
        if not rem_h and not rem_i and not rem_e:
            return DeltaOutcome(
                rel_path, "applied", "singularity runtime hooks absent"
            )
        return DeltaOutcome(
            rel_path,
            "pending",
            f"remove {len(rem_h)} glob handler(s), "
            f"{len(rem_i)} startup(s), {len(rem_e)} event call(s)",
            new_text=cur,
        )

    return _transform


def _top_handler_remove(
    rel_path: str, handler_names: frozenset[str], label: str
) -> Callable[[str], DeltaOutcome]:
    def _transform(text: str) -> DeltaOutcome:
        cur, removed = strip_top_runtime_handlers(text, handler_names)
        if not removed:
            return DeltaOutcome(rel_path, "applied", f"{label} absent")
        return DeltaOutcome(
            rel_path, "pending", f"remove {len(removed)} {label}", new_text=cur
        )

    return _transform


def _content_remove(
    rel_path: str,
    ids: frozenset[str],
    comment: Optional[str],
    label: str,
) -> Callable[[str], DeltaOutcome]:
    def _transform(text: str) -> DeltaOutcome:
        cur, removed = strip_content_add_blocks(text, ids, comment)
        if not removed:
            return DeltaOutcome(rel_path, "applied", f"{label} absent")
        return DeltaOutcome(
            rel_path, "pending", f"remove {len(removed)} {label}", new_text=cur
        )

    return _transform


def transform_dda_h09(text: str) -> DeltaOutcome:
    """Apply PR #1410 banishment delta to data/mods/dda/eoc_handlers_09.lua."""
    rel = "data/mods/dda/eoc_handlers_09.lua"
    old_call = 'H.eoc_cast_spell(H.u(ctx), "BEGONE_SHADOW", false, nil)'
    new_call = 'H.eoc_cast_spell(H.u(ctx), "SPELL_BANISH_SELF", false, nil)'
    has_old = old_call in text
    has_new = new_call in text
    has_target = 'EOC["EOC_BANISH_TARGET_MONSTER"] = function(ctx)' in text
    if not has_old and has_new and has_target:
        return DeltaOutcome(rel, "applied", "banishment EOCs updated")
    cur = text
    if has_old:
        cur = cur.replace(old_call, new_call, 1)
    elif not has_new:
        return DeltaOutcome(rel, "error", "missing EOC_BANISH_SELF spell call")
    if not has_target:
        anchor = (
            '    EOC["EOC_BANISH_SELF"] = function(ctx)\n'
            f"    {new_call}\n"
            "    return true\n"
            "    end\n"
        )
        if anchor not in cur:
            return DeltaOutcome(rel, "error", "missing EOC_BANISH_SELF block")
        cur = cur.replace(anchor, anchor + BANISH_TARGET_BLOCK, 1)
    return DeltaOutcome(
        rel,
        "pending",
        "switch EOC_BANISH_SELF to SPELL_BANISH_SELF and add "
        "EOC_BANISH_TARGET_MONSTER",
        new_text=cur,
    )


def transform_defense_mode(text: str) -> DeltaOutcome:
    """Apply PR #1352 wave 50 shadow cleanup in Defense_Mode."""
    rel = "data/mods/Defense_Mode/eoc_handlers_01.lua"
    cur, removed = strip_eoc_handler_blocks(
        text, frozenset({"DEFENSE_MODE_WAVE_SPECIAL_SHADOW"})
    )
    old_cond = ' or (H.global_var_num("wave_number") == 50)'
    old_call = (
        '        H.run_eoc("DEFENSE_MODE_WAVE_SPECIAL_SHADOW", '
        "ctx, nil, nil, nil)\n"
    )
    changed = bool(removed) or (old_cond in cur) or (old_call in cur)
    cur = cur.replace(old_cond, "").replace(old_call, "")
    if not changed:
        return DeltaOutcome(rel, "applied", "wave 50 shadow EOC removed")
    return DeltaOutcome(
        rel,
        "pending",
        "remove wave 50 condition, call, and DEFENSE_MODE_WAVE_SPECIAL_SHADOW",
        new_text=cur,
    )


def transform_xedra_dialogue(text: str) -> DeltaOutcome:
    """Update Boann quest counts and remove shadow mission handlers."""
    rel = "data/mods/Xedra_Evolved/dialogue_handlers.lua"
    cur = text
    thresholds = (
        (
            "dlg_p_xedra_evolved_7ca7adc11f7e",
            "Boann_Quests_Completed",
            "< 10",
            "< 9",
        ),
        (
            "dlg_p_xedra_evolved_04093a51dc35",
            "Boann_Quests_Completed",
            ">= 10",
            ">= 9",
        ),
        (
            "dlg_p_xedra_evolved_4df51e8438f5",
            "Boann_Quests_Accepted",
            "== 10",
            "== 9",
        ),
    )
    edits = 0
    for hid, var, old_op, new_op in thresholds:
        old = (
            f'ccb.runtime.handler("{hid}", function(ctx)\n'
            f'    return (H.global_var_num("{var}") {old_op})\nend)'
        )
        new = (
            f'ccb.runtime.handler("{hid}", function(ctx)\n'
            f'    return (H.global_var_num("{var}") {new_op})\nend)'
        )
        if old in cur:
            cur = cur.replace(old, new, 1)
            edits += 1
        elif new not in cur:
            return DeltaOutcome(rel, "error", f"missing handler {hid}")
    cur, removed = strip_top_runtime_handlers(
        cur,
        frozenset(
            {
                "dlg_p_xedra_evolved_1f936a76f1ea",
                "dlg_a_xedra_evolved_f5ff0d9bcf33",
            }
        ),
    )
    if edits == 0 and not removed:
        return DeltaOutcome(rel, "applied", "Boann dialogue deltas applied")
    return DeltaOutcome(
        rel,
        "pending",
        f"update {edits} Boann threshold(s), remove {len(removed)} shadow "
        "dialogue handler(s)",
        new_text=cur,
    )


def transform_xedra_h04(text: str) -> DeltaOutcome:
    """Remove XE #1352 overrides and route Anathema through PR #1410."""
    rel = "data/mods/Xedra_Evolved/eoc_handlers_04.lua"
    cur, removed = strip_eoc_handler_blocks(text, XEDRA_H04_REMOVE)
    anathema_updated = False
    if ANATHEMA_OLD_CALL in cur:
        cur = cur.replace(ANATHEMA_OLD_CALL, ANATHEMA_NEW_CALL, 1)
        anathema_updated = True
    elif ANATHEMA_NEW_CALL not in cur:
        return DeltaOutcome(
            rel, "error", "missing EOC_ANATHEMA_WITHDRAWS_FOR_NOW call"
        )
    if not removed and not anathema_updated:
        return DeltaOutcome(
            rel, "applied", "Xedra eoc_handlers_04 deltas applied"
        )
    return DeltaOutcome(
        rel,
        "pending",
        f"remove {len(removed)} shadow handler(s) and update Anathema banish",
        new_text=cur,
    )


def transform_dda_snippets(text: str) -> DeltaOutcome:
    """Remove obsolete shadow/reclaimer warning snippet categories."""
    rel = "data/mods/dda/snippets.lua"
    cur, removed = strip_snippet_categories(text, DDA_SNIPPET_IDS)
    if not removed:
        return DeltaOutcome(rel, "applied", "singularity snippets absent")
    return DeltaOutcome(
        rel,
        "pending",
        f"remove {len(removed)} snippet category block(s)",
        new_text=cur,
    )


def build_transforms() -> list[tuple[str, Callable[[str], DeltaOutcome]]]:
    """Assemble ordered list of all file delta transforms."""
    items: list[tuple[str, Callable[[str], DeltaOutcome]]] = [
        ("data/mods/dda/eoc_handlers_09.lua", transform_dda_h09),
        ("data/mods/Defense_Mode/eoc_handlers_01.lua", transform_defense_mode),
        (
            "data/mods/Xedra_Evolved/dialogue_handlers.lua",
            transform_xedra_dialogue,
        ),
        ("data/mods/Xedra_Evolved/eoc_handlers_04.lua", transform_xedra_h04),
        ("data/mods/dda/snippets.lua", transform_dda_snippets),
    ]
    for rel, ids, label in HANDLER_REMOVE_SPECS:
        items.append((rel, _handler_remove_only(rel, ids, label)))
    for rel, gids, evs in RUNTIME_REMOVE_SPECS:
        items.append((rel, _runtime_glob_remove(rel, gids, evs)))
    for rel, names, label in TOP_HANDLER_REMOVE_SPECS:
        items.append((rel, _top_handler_remove(rel, names, label)))
    for rel, ids, comment, label in CONTENT_REMOVE_SPECS:
        items.append((rel, _content_remove(rel, ids, comment, label)))
    return items


def evaluate_all(target_root: Path) -> list[DeltaOutcome]:
    """Evaluate all EOC, dialogue, and coupled singularity deltas."""
    outcomes: list[DeltaOutcome] = []
    for rel in OBSOLETE_FILES:
        if (target_root / rel).exists():
            outcomes.append(
                DeltaOutcome(
                    rel,
                    "pending",
                    "delete obsolete singularity file",
                    delete_target=True,
                )
            )
        else:
            outcomes.append(
                DeltaOutcome(rel, "applied", "obsolete file already absent")
            )
    for rel, fn in build_transforms():
        path = target_root / rel
        if not path.is_file():
            outcomes.append(
                DeltaOutcome(rel, "error", f"missing target file: {rel}")
            )
            continue
        outcomes.append(fn(path.read_text(encoding="utf-8")))
    return outcomes


def apply_outcomes(target_root: Path, outcomes: list[DeltaOutcome]) -> int:
    """Write pending updates/deletions to target_root."""
    errors = 0
    for item in outcomes:
        path = target_root / item.rel_path
        if item.status == "error":
            errors += 1
        elif item.status == "pending":
            if item.delete_target:
                path.unlink()
                item.status = "deleted"
            elif item.new_text is not None:
                path.write_text(item.new_text, encoding="utf-8")
                item.status = "updated"
    return errors


def parse_args(argv: Optional[list[str]] = None) -> argparse.Namespace:
    """Parse command line arguments."""
    default_root = Path(__file__).resolve().parents[2]
    parser = argparse.ArgumentParser(
        description="Apply PR #1352 and #1410 EOC/dialogue deltas."
    )
    group = parser.add_mutually_exclusive_group()
    group.add_argument(
        "--dry-run",
        action="store_true",
        help="Preview pending deltas without writing changes (default).",
    )
    group.add_argument(
        "--apply",
        action="store_true",
        help="Apply pending deltas idempotently to target root.",
    )
    group.add_argument(
        "--check",
        action="store_true",
        help="Verify all deltas are applied; exit non-zero on drift.",
    )
    parser.add_argument(
        "--target-root",
        type=Path,
        default=default_root,
        help="Repository root directory to inspect or update.",
    )
    return parser.parse_args(argv)


def main(argv: Optional[list[str]] = None) -> int:
    """CLI entry point."""
    args = parse_args(argv)
    outcomes = evaluate_all(args.target_root.resolve())
    errors = (
        apply_outcomes(args.target_root.resolve(), outcomes)
        if args.apply
        else sum(1 for item in outcomes if item.status == "error")
    )
    pending = sum(1 for item in outcomes if item.status == "pending")
    changed = sum(
        1 for item in outcomes if item.status in ("updated", "deleted")
    )
    applied = sum(1 for item in outcomes if item.status == "applied")

    for item in outcomes:
        print(f"[{item.status.upper()}] {item.rel_path}: {item.detail}")
    print(
        f"Summary: total={len(outcomes)} applied={applied} "
        f"changed={changed} pending={pending} errors={errors}"
    )
    if errors:
        return 2
    if args.check and pending:
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
