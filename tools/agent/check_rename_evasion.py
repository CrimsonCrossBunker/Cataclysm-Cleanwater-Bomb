#!/usr/bin/env python3
"""Detect R1 rename-evasion across WP diffs per R-Plan v2.1 §2.2 & §4.7."""

from __future__ import annotations

import argparse
from collections import Counter
import json
import math
from pathlib import Path
import re
import subprocess
import sys
from typing import Any

try:
    from check_arch_boundaries import (
        INCLUDE_RE,
        ensure_no_obj_lua,
        strip_comments_and_strings,
    )
    from check_refactor_completion import (
        D1_RE,
        D2_RE,
        D3_IS_REMOTE_PLAYER_RE,
        D3_MP_DYNAMIC_CAST_RE,
        G1_PATTERNS,
        G2_PATTERNS,
        G4_PATTERNS,
        SIM_ENTRY_FILES,
        SIM_SKIP_DIRS,
        SOURCE_SUFFIXES,
        T1_LEGACY_RE,
        T1_RE,
        T2_LEGACY_RE,
        T2_RE,
        U1_LEGACY_RE,
        U1_RE,
        U2_RE,
    )
except ImportError:  # pragma: no cover
    from tools.agent.check_arch_boundaries import (
        INCLUDE_RE,
        ensure_no_obj_lua,
        strip_comments_and_strings,
    )
    from tools.agent.check_refactor_completion import (
        D1_RE,
        D2_RE,
        D3_IS_REMOTE_PLAYER_RE,
        D3_MP_DYNAMIC_CAST_RE,
        G1_PATTERNS,
        G2_PATTERNS,
        G4_PATTERNS,
        SIM_ENTRY_FILES,
        SIM_SKIP_DIRS,
        SOURCE_SUFFIXES,
        T1_LEGACY_RE,
        T1_RE,
        T2_LEGACY_RE,
        T2_RE,
        U1_LEGACY_RE,
        U1_RE,
        U2_RE,
    )


REPO_ROOT = Path(__file__).resolve().parents[2]
DEFAULT_APPROVED_FILE = Path("ai/refactor/behavior-changes.md")

IDENT_RE = re.compile(r"\b[A-Za-z_][A-Za-z0-9_]*\b")
HUNK_RE = re.compile(r"^@@ -(\d+)(?:,(\d+))? \+(\d+)(?:,(\d+))? @@")

CPP_NON_NEW_TOKENS = frozenset({
    "alignas", "alignof", "and", "and_eq", "asm", "auto", "bitand", "bitor",
    "bool", "break", "case", "catch", "char", "char8_t", "char16_t", "char32_t",
    "class", "compl", "concept", "const", "consteval", "constexpr", "constinit",
    "const_cast", "continue", "co_await", "co_return", "co_yield", "decltype",
    "default", "delete", "do", "double", "dynamic_cast", "else", "enum",
    "explicit", "export", "extern", "false", "final", "float", "for", "friend",
    "goto", "if", "inline", "int", "long", "mutable", "namespace", "new",
    "noexcept", "not", "not_eq", "nullptr", "operator", "or", "or_eq", "override",
    "private", "protected", "public", "register", "reinterpret_cast", "requires",
    "return", "short", "signed", "sizeof", "static", "static_assert",
    "static_cast", "struct", "switch", "template", "this", "thread_local",
    "throw", "true", "try", "typedef", "typeid", "typename", "union", "unsigned",
    "using", "virtual", "void", "volatile", "wchar_t", "while", "xor", "xor_eq",
    "std", "size_t", "ssize_t", "ptrdiff_t", "int8_t", "int16_t", "int32_t",
    "int64_t", "uint8_t", "uint16_t", "uint32_t", "uint64_t", "string",
    "string_view", "vector", "map", "set", "unordered_map", "unordered_set",
    "optional", "pair", "tuple", "unique_ptr", "shared_ptr", "move", "forward",
    "make_unique", "make_shared", "begin", "end",
})

# Monitor both individual patterns (to catch e.g. is_avatar -> requires_prompts, query_yn -> confirm_yn_or_headless)
# and per-category aggregates (to catch splitting 1 old pattern across 1 new wrapper).
MONITORED_SINGLE_PATTERNS: list[tuple[str, str, re.Pattern[str]]] = [
    *[("G1", k, p) for k, p in G1_PATTERNS.items()],
    *[("G2", k, p) for k, p in G2_PATTERNS.items()],
    *[("G4", k, p) for k, p in G4_PATTERNS.items()],
    ("U1", "query_yn(", re.compile(r"\bquery_yn\s*\(")),
    ("U1", "query_ynq(", re.compile(r"\bquery_ynq\s*\(")),
    ("U1", "uilist", re.compile(r"\builist\b")),
    ("U1", "popup(", re.compile(r"\bpopup\s*\(")),
    ("U1", "query_popup", re.compile(r"\bquery_popup\b")),
    ("U1", "string_input_popup", re.compile(r"\bstring_input_popup(?:_imgui)?\b")),
    ("U1", "number_input_popup", re.compile(r"\bnumber_input_popup\b")),
    ("U1", "get_input_event(", re.compile(r"\bget_input_event\s*\(")),
    ("U1", "legacy_frontends_ui", re.compile(r"\bccb::legacy_frontends::[A-Za-z0-9_:]*[A-Za-z0-9_]+\s*\(")),
    ("U1", "legacy_prompt_wrappers", re.compile(r"\b(?:confirm|choose|notify)_[A-Za-z0-9_]+\s*\(")),
    ("U2", "try_headless_*", re.compile(r"\btry_headless_[A-Za-z0-9_]+\b")),
    ("U2", "has_active_ui_prompt_hook", re.compile(r"\bhas_active_ui_prompt_hook\b")),
    ("U2", "*_or_headless", re.compile(r"\b[A-Za-z0-9_]*_or_headless[A-Za-z0-9_]*\b")),
    ("U2", "is_*_headless", re.compile(r"\bis_[A-Za-z0-9_]*headless[A-Za-z0-9_]*\s*\(")),
    ("T1", "is_avatar(", re.compile(r"\bis_avatar\s*\(")),
    ("T1", "as_avatar(", re.compile(r"\bas_avatar\s*\(")),
    ("T1", "requires_prompts", re.compile(r"\brequires_prompts\b")),
    ("T1", "controllable_by_player", re.compile(r"\bcontrollable_by_player\b")),
    ("T1", "is_player_controlled(", re.compile(r"\bis_player_controlled\s*\(")),
    ("T1", "is_primary_player(", re.compile(r"\bis_primary_player\s*\(")),
    ("T2", "is_npc(", re.compile(r"\bis_npc\s*\(")),
    ("T2", "as_npc(", re.compile(r"\bas_npc\s*\(")),
    ("T2", "is_monster(", re.compile(r"\bis_monster\s*\(")),
    ("T2", "as_monster(", re.compile(r"\bas_monster\s*\(")),
    ("T2", "as_character(", re.compile(r"\bas_character\s*\(")),
    ("T2", "dynamic_cast<", re.compile(r"\bdynamic_cast\s*<")),
    ("T2", "is_monster_archetype(", re.compile(r"\bis_monster_archetype\s*\(")),
    ("T2", "is_character_archetype(", re.compile(r"\bis_character_archetype\s*\(")),
    ("T2", "is_ai_controlled(", re.compile(r"\bis_ai_controlled\s*\(")),
    ("D1", "activity_handlers::", D1_RE),
    ("D2", "D2_eoc", D2_RE),
    ("D3", "is_remote_player(", D3_IS_REMOTE_PLAYER_RE),
    ("D3", "dynamic_cast<*activity_actor", D3_MP_DYNAMIC_CAST_RE),
]

MONITORED_GROUP_PATTERNS: list[tuple[str, str, re.Pattern[str]]] = [
    ("G1", "G1(total)", re.compile("|".join(f"(?:{p.pattern})" for p in G1_PATTERNS.values()))),
    ("G2", "G2(total)", re.compile("|".join(f"(?:{p.pattern})" for p in G2_PATTERNS.values()))),
    ("G4", "G4(total)", re.compile("|".join(f"(?:{p.pattern})" for p in G4_PATTERNS.values()))),
    ("U1", "U1(total)", U1_LEGACY_RE),
    ("U2", "U2(total)", U2_RE),
    ("T1", "T1_legacy(total)", T1_LEGACY_RE),
    ("T1", "T1(total)", T1_RE),
    ("T2", "T2_legacy(total)", T2_LEGACY_RE),
    ("T2", "T2(total)", T2_RE),
]


def _is_sim_rel(rel_posix: str) -> bool:
    p = Path(rel_posix)
    parts = p.parts
    if len(parts) < 2 or parts[0] != "src":
        return False
    if parts[1] in SIM_SKIP_DIRS:
        return False
    if p.suffix not in SOURCE_SUFFIXES:
        return False
    if rel_posix in SIM_ENTRY_FILES:
        return False
    return True


def load_approved_identifiers(approved_path: Path | None) -> set[str]:
    """Load explicitly approved R1 replacement identifiers from behavior-changes.md."""
    if approved_path is None or not approved_path.is_file():
        return set()
    approved: set[str] = set()
    in_r1_section = False
    for raw in approved_path.read_text(encoding="utf-8", errors="replace").splitlines():
        s = raw.strip()
        if s.startswith("## "):
            in_r1_section = "Approved R1" in s
            continue
        if in_r1_section and s.startswith("|") and not s.startswith("| ---"):
            cols = [c.strip() for c in s.strip("|").split("|")]
            if cols and cols[-1].lower() in ("approved", "verified"):
                for ident in re.findall(r"`([A-Za-z_][A-Za-z0-9_]*)`", raw):
                    approved.add(ident)
        m = re.match(r"<!--\s*R1_APPROVED\s*:\s*([^-]+)-->", s)
        if m:
            for ident in IDENT_RE.findall(m.group(1)):
                approved.add(ident)
    return approved


def _git_show_lines(root: Path, rev: str | None, rel_posix: str) -> list[str] | None:
    if rev is None:
        fpath = root / rel_posix
        if not fpath.is_file():
            return None
        raw = fpath.read_text(encoding="utf-8", errors="replace")
    else:
        proc = subprocess.run(
            ["git", "show", f"{rev}:{rel_posix}"],
            cwd=root,
            stdout=subprocess.PIPE,
            stderr=subprocess.DEVNULL,
            check=False,
        )
        if proc.returncode != 0:
            return None
        raw = proc.stdout.decode("utf-8", errors="replace")
    raw_lines = raw.splitlines()
    stripped_lines = strip_comments_and_strings(raw).splitlines()
    # Keep non-include lines cleanly aligned 1:1 with raw line numbers.
    out: list[str] = []
    for raw_ln, code_ln in zip(raw_lines, stripped_lines):
        out.append("" if INCLUDE_RE.match(raw_ln) else code_ln)
    return out


def _strip_diff_path(raw_tok: str) -> str | None:
    tok = raw_tok.strip()
    if tok.startswith('"') and tok.endswith('"') and len(tok) >= 2:
        tok = tok[1:-1]
    if tok == "/dev/null":
        return None
    if tok.startswith(("a/", "b/")):
        return tok[2:]
    return tok


def extract_changed_sim_code_from_patch(
    patch_text: str,
    root: Path | None = None,
    rev_pair: tuple[str, str | None] | None = None,
) -> tuple[dict[str, list[str]], dict[str, list[str]]]:
    """Return (minus_by_file, plus_by_file) stripped non-include code lines across SIM files."""
    minus_by_file: dict[str, list[str]] = {}
    plus_by_file: dict[str, list[str]] = {}

    old_file: str | None = None
    new_file: str | None = None
    old_in_sim = False
    new_in_sim = False
    raw_minus_lines: list[str] = []
    raw_plus_lines: list[str] = []
    hunk_old_lines: list[tuple[int, int]] = []
    hunk_new_lines: list[tuple[int, int]] = []

    def flush_file() -> None:
        nonlocal raw_minus_lines, raw_plus_lines, hunk_old_lines, hunk_new_lines
        if old_file and old_in_sim and (hunk_old_lines or raw_minus_lines):
            old_stripped = (
                _git_show_lines(root, rev_pair[0], old_file)
                if (root is not None and rev_pair is not None and hunk_old_lines)
                else None
            )
            if old_stripped is not None:
                m_lines: list[str] = []
                for start, count in hunk_old_lines:
                    for ln in range(start, min(start + count, len(old_stripped) + 1)):
                        if ln >= 1 and old_stripped[ln - 1].strip():
                            m_lines.append(old_stripped[ln - 1])
                if m_lines:
                    minus_by_file[old_file] = m_lines
            elif raw_minus_lines:
                m_txt = strip_comments_and_strings(
                    "\n".join(ln for ln in raw_minus_lines if not INCLUDE_RE.match(ln))
                )
                minus_by_file[old_file] = [ln for ln in m_txt.splitlines() if ln.strip()]

        if new_file and new_in_sim and (hunk_new_lines or raw_plus_lines):
            new_stripped = (
                _git_show_lines(root, rev_pair[1], new_file)
                if (root is not None and rev_pair is not None and hunk_new_lines)
                else None
            )
            if new_stripped is not None:
                p_lines: list[str] = []
                for start, count in hunk_new_lines:
                    for ln in range(start, min(start + count, len(new_stripped) + 1)):
                        if ln >= 1 and new_stripped[ln - 1].strip():
                            p_lines.append(new_stripped[ln - 1])
                if p_lines:
                    plus_by_file[new_file] = p_lines
            elif raw_plus_lines:
                p_txt = strip_comments_and_strings(
                    "\n".join(ln for ln in raw_plus_lines if not INCLUDE_RE.match(ln))
                )
                plus_by_file[new_file] = [ln for ln in p_txt.splitlines() if ln.strip()]

        raw_minus_lines = []
        raw_plus_lines = []
        hunk_old_lines = []
        hunk_new_lines = []

    for line in patch_text.splitlines():
        if line.startswith("diff --git "):
            flush_file()
            old_file = None
            new_file = None
            old_in_sim = False
            new_in_sim = False
            continue
        if line.startswith("--- "):
            old_file = _strip_diff_path(line[4:])
            old_in_sim = bool(old_file and _is_sim_rel(old_file))
            continue
        if line.startswith("+++ "):
            new_file = _strip_diff_path(line[4:])
            new_in_sim = bool(new_file and _is_sim_rel(new_file))
            continue
        if not (old_in_sim or new_in_sim):
            continue
        hm = HUNK_RE.match(line)
        if hm:
            o_start = int(hm.group(1))
            o_cnt = int(hm.group(2)) if hm.group(2) is not None else 1
            n_start = int(hm.group(3))
            n_cnt = int(hm.group(4)) if hm.group(4) is not None else 1
            if o_cnt > 0:
                hunk_old_lines.append((o_start, o_cnt))
            if n_cnt > 0:
                hunk_new_lines.append((n_start, n_cnt))
            continue
        if old_in_sim and line.startswith("-") and not line.startswith("--- "):
            raw_minus_lines.append(line[1:])
        elif new_in_sim and line.startswith("+") and not line.startswith("+++ "):
            raw_plus_lines.append(line[1:])

    flush_file()
    return minus_by_file, plus_by_file


def analyze_rename_evasion(
    patch_text: str,
    *,
    root: Path | None = None,
    rev_pair: tuple[str, str | None] | None = None,
    approved_identifiers: set[str] | None = None,
    min_deletions: int = 20,
    ratio: float = 0.6,
) -> dict[str, Any]:
    """Inspect SIM diff hunks for G/U/T/D deletion paired with identifier substitution."""
    approved = approved_identifiers or set()
    minus_by_file, plus_by_file = extract_changed_sim_code_from_patch(
        patch_text, root=root, rev_pair=rev_pair
    )
    all_minus = "\n".join(ln for lines in minus_by_file.values() for ln in lines)
    all_plus = "\n".join(ln for lines in plus_by_file.values() for ln in lines)

    # Count net identifier deltas (added - removed) across SIM hunks.
    plus_idents = Counter(IDENT_RE.findall(all_plus))
    minus_idents = Counter(IDENT_RE.findall(all_minus))
    candidate_new_idents: dict[str, tuple[int, int, int]] = {}
    for ident, p_cnt in plus_idents.items():
        if ident in CPP_NON_NEW_TOKENS or ident in approved or len(ident) < 3:
            continue
        m_cnt = minus_idents.get(ident, 0)
        net_add = p_cnt - m_cnt
        if net_add > 0:
            candidate_new_idents[ident] = (net_add, p_cnt, m_cnt)

    # Top files contributing to each identifier.
    def top_files_for_pattern(pat: re.Pattern[str], source_map: dict[str, list[str]]) -> list[dict[str, Any]]:
        rows = []
        for fpath, lines in source_map.items():
            cnt = len(pat.findall("\n".join(lines)))
            if cnt > 0:
                rows.append({"file": fpath, "count": cnt})
        rows.sort(key=lambda r: (-r["count"], r["file"]))
        return rows[:5]

    violations: list[dict[str, Any]] = []
    seen_group_ident: set[tuple[str, str]] = set()
    deleted_summary: list[dict[str, Any]] = []

    for group, pat_name, pat in MONITORED_SINGLE_PATTERNS + MONITORED_GROUP_PATTERNS:
        m_cnt = len(pat.findall(all_minus))
        p_cnt = len(pat.findall(all_plus))
        net_del = m_cnt - p_cnt
        if net_del >= min_deletions:
            threshold = math.ceil(net_del * ratio - 1e-9)
            deleted_summary.append({
                "group": group,
                "pattern": pat_name,
                "removed": m_cnt,
                "added": p_cnt,
                "net_deleted": net_del,
                "new_ident_threshold": threshold,
            })
            # Check all newly net-added identifiers >= threshold.
            matches = [
                (ident, net_add, plus_c, minus_c)
                for ident, (net_add, plus_c, minus_c) in candidate_new_idents.items()
                if net_add >= threshold
            ]
            matches.sort(key=lambda x: (-x[1], x[0]))
            for ident, net_add, plus_c, minus_c in matches[:10]:
                if (group, ident) in seen_group_ident:
                    continue
                seen_group_ident.add((group, ident))
                ident_pat = re.compile(rf"\b{re.escape(ident)}\b")
                violations.append({
                    "group": group,
                    "deleted_pattern": pat_name,
                    "net_deleted": net_del,
                    "removed": m_cnt,
                    "added": p_cnt,
                    "replacement_identifier": ident,
                    "net_added": net_add,
                    "plus_count": plus_c,
                    "minus_count": minus_c,
                    "threshold": threshold,
                    "top_deleted_files": top_files_for_pattern(pat, minus_by_file),
                    "top_added_files": top_files_for_pattern(ident_pat, plus_by_file),
                })

    return {
        "R1": len(violations),
        "passed": len(violations) == 0,
        "deleted_patterns_ge_min": deleted_summary,
        "violations": violations,
    }


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=REPO_ROOT)
    parser.add_argument("--diff", default="HEAD~1..HEAD", help="Git revision range, e.g. A..B")
    parser.add_argument("--patch-file", type=Path, default=None)
    parser.add_argument("--approved-file", type=Path, default=None)
    parser.add_argument("--min-deletions", type=int, default=20)
    parser.add_argument("--ratio", type=float, default=0.6)
    parser.add_argument("--json", action="store_true")
    args = parser.parse_args(argv)

    root = args.root.resolve()
    ensure_no_obj_lua(root)
    approved_path = (
        args.approved_file.resolve()
        if args.approved_file is not None
        else (root / DEFAULT_APPROVED_FILE)
    )
    approved = load_approved_identifiers(approved_path)

    rev_pair: tuple[str, str | None] | None = None
    if args.patch_file is not None:
        patch_text = args.patch_file.read_text(encoding="utf-8", errors="replace")
    else:
        if "..." in args.diff:
            left, right = args.diff.split("...", 1)
            merge_base = subprocess.check_output(
                ["git", "merge-base", left or "HEAD", right or "HEAD"],
                cwd=root,
                text=True,
                errors="replace",
            ).strip()
            rev_pair = (merge_base, right or None)
        elif ".." in args.diff:
            parts = args.diff.split("..", 1)
            rev_pair = (parts[0] or "HEAD", parts[1] or None)
        else:
            rev_pair = (args.diff, None)
        patch_text = subprocess.check_output(
            ["git", "diff", "--no-renames", "-U0", args.diff, "--", "src/"],
            cwd=root,
            text=True,
            errors="replace",
        )

    res = analyze_rename_evasion(
        patch_text,
        root=root if args.patch_file is None else None,
        rev_pair=rev_pair,
        approved_identifiers=approved,
        min_deletions=args.min_deletions,
        ratio=args.ratio,
    )

    if args.json:
        print(json.dumps(res, indent=2))
    else:
        print(f"R1 Rename Evasion Gate: {'PASSED' if res['passed'] else 'FAILED'} (R1={res['R1']})")
        for v in res["violations"]:
            print(
                f"  [{v['group']}] {v['deleted_pattern']} net_del={v['net_deleted']} "
                f"-> '{v['replacement_identifier']}' net_add={v['net_added']} (threshold={v['threshold']})"
            )
    return 0 if res["passed"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
