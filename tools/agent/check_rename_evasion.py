#!/usr/bin/env python3
"""Detect R1 rename-evasion across WP diffs per R-Plan v2.1 §2.2 & §4.7."""

from __future__ import annotations

import argparse
from collections import Counter
import io
import json
import math
from pathlib import Path
import re
import subprocess
import tarfile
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
        U2_PORT_PROBE_RE,
        U2_RE,
    )
    from function_metrics import (
        U5_FORBIDDEN_BRIDGE_RE,
        U5_PROMPT_REVERSE_HELPER_NAMES,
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
        U2_PORT_PROBE_RE,
        U2_RE,
    )
    from tools.agent.function_metrics import (
        U5_FORBIDDEN_BRIDGE_RE,
        U5_PROMPT_REVERSE_HELPER_NAMES,
    )


REPO_ROOT = Path(__file__).resolve().parents[2]
DEFAULT_APPROVED_FILE = Path("ai/refactor/behavior-changes.md")
DEFAULT_RATCHET_FILE = Path("ai/refactor/ratchet.json")
WP_COMMIT_RE = re.compile(r"^\[(R\d+\.(?:H|\d+))([^\]]*)\]")

IDENT_RE = re.compile(r"\b[A-Za-z_][A-Za-z0-9_]*\b")
HUNK_RE = re.compile(r"^@@ -(\d+)(?:,(\d+))? \+(\d+)(?:,(\d+))? @@")

CPP_NON_NEW_TOKENS = frozenset(
    {
        "alignas",
        "alignof",
        "and",
        "and_eq",
        "asm",
        "auto",
        "bitand",
        "bitor",
        "bool",
        "break",
        "case",
        "catch",
        "char",
        "char8_t",
        "char16_t",
        "char32_t",
        "class",
        "compl",
        "concept",
        "const",
        "consteval",
        "constexpr",
        "constinit",
        "const_cast",
        "continue",
        "co_await",
        "co_return",
        "co_yield",
        "decltype",
        "default",
        "delete",
        "do",
        "double",
        "dynamic_cast",
        "else",
        "enum",
        "explicit",
        "export",
        "extern",
        "false",
        "final",
        "float",
        "for",
        "friend",
        "goto",
        "if",
        "inline",
        "int",
        "long",
        "mutable",
        "namespace",
        "new",
        "noexcept",
        "not",
        "not_eq",
        "nullptr",
        "operator",
        "or",
        "or_eq",
        "override",
        "private",
        "protected",
        "public",
        "register",
        "reinterpret_cast",
        "requires",
        "return",
        "short",
        "signed",
        "sizeof",
        "static",
        "static_assert",
        "static_cast",
        "struct",
        "switch",
        "template",
        "this",
        "thread_local",
        "throw",
        "true",
        "try",
        "typedef",
        "typeid",
        "typename",
        "union",
        "unsigned",
        "using",
        "virtual",
        "void",
        "volatile",
        "wchar_t",
        "while",
        "xor",
        "xor_eq",
        "std",
        "size_t",
        "ssize_t",
        "ptrdiff_t",
        "int8_t",
        "int16_t",
        "int32_t",
        "int64_t",
        "uint8_t",
        "uint16_t",
        "uint32_t",
        "uint64_t",
        "string",
        "string_view",
        "vector",
        "map",
        "set",
        "unordered_map",
        "unordered_set",
        "optional",
        "pair",
        "tuple",
        "unique_ptr",
        "shared_ptr",
        "move",
        "forward",
        "make_unique",
        "make_shared",
        "begin",
        "end",
    }
)

# Monitor both individual patterns (to catch e.g. is_avatar ->
# requires_prompts, query_yn -> confirm_yn_or_headless)
# and per-category aggregates (to catch splitting 1 old pattern across 1 new
# wrapper).
MONITORED_SINGLE_PATTERNS: list[tuple[str, str, re.Pattern[str]]] = [
    *[("G1", k, p) for k, p in G1_PATTERNS.items()],
    *[("G2", k, p) for k, p in G2_PATTERNS.items()],
    *[("G4", k, p) for k, p in G4_PATTERNS.items()],
    ("U1", "query_yn(", re.compile(r"\bquery_yn\s*\(")),
    ("U1", "query_ynq(", re.compile(r"\bquery_ynq\s*\(")),
    ("U1", "uilist", re.compile(r"\builist\b")),
    ("U1", "popup(", re.compile(r"\bpopup\s*\(")),
    ("U1", "query_popup", re.compile(r"\bquery_popup\b")),
    (
        "U1",
        "string_input_popup",
        re.compile(r"\bstring_input_popup(?:_imgui)?\b"),
    ),
    ("U1", "number_input_popup", re.compile(r"\bnumber_input_popup\b")),
    ("U1", "get_input_event(", re.compile(r"\bget_input_event\s*\(")),
    (
        "U1",
        "legacy_frontends_ui",
        re.compile(
            r"\bccb::legacy_frontends::[A-Za-z0-9_:]*[A-Za-z0-9_]+\s*\("
        ),
    ),
    (
        "U1",
        "legacy_prompt_wrappers",
        re.compile(r"\b(?:confirm|choose|notify)_[A-Za-z0-9_]+\s*\("),
    ),
    ("U2", "try_headless_*", re.compile(r"\btry_headless_[A-Za-z0-9_]+\b")),
    (
        "U2",
        "has_active_ui_prompt_hook",
        re.compile(r"\bhas_active_ui_prompt_hook\b"),
    ),
    (
        "U2",
        "*_or_headless",
        re.compile(r"\b[A-Za-z0-9_]*_or_headless[A-Za-z0-9_]*\b"),
    ),
    (
        "U2",
        "is_*_headless",
        re.compile(r"\bis_[A-Za-z0-9_]*headless[A-Za-z0-9_]*\s*\("),
    ),
    ("U2", "port/driver_probe", U2_PORT_PROBE_RE),
    ("T1", "is_avatar(", re.compile(r"\bis_avatar\s*\(")),
    ("T1", "as_avatar(", re.compile(r"\bas_avatar\s*\(")),
    ("T1", "requires_prompts", re.compile(r"\brequires_prompts\b")),
    (
        "T1",
        "controllable_by_player",
        re.compile(r"\bcontrollable_by_player\b"),
    ),
    (
        "T1",
        "is_player_controlled(",
        re.compile(r"\bis_player_controlled\s*\("),
    ),
    ("T1", "is_primary_player(", re.compile(r"\bis_primary_player\s*\(")),
    ("T2", "is_npc(", re.compile(r"\bis_npc\s*\(")),
    ("T2", "as_npc(", re.compile(r"\bas_npc\s*\(")),
    ("T2", "is_monster(", re.compile(r"\bis_monster\s*\(")),
    ("T2", "as_monster(", re.compile(r"\bas_monster\s*\(")),
    ("T2", "as_character(", re.compile(r"\bas_character\s*\(")),
    ("T2", "dynamic_cast<", re.compile(r"\bdynamic_cast\s*<")),
    (
        "T2",
        "is_monster_archetype(",
        re.compile(r"\bis_monster_archetype\s*\("),
    ),
    (
        "T2",
        "is_character_archetype(",
        re.compile(r"\bis_character_archetype\s*\("),
    ),
    ("T2", "is_ai_controlled(", re.compile(r"\bis_ai_controlled\s*\(")),
    ("D1", "activity_handlers::", D1_RE),
    ("D2", "D2_eoc", D2_RE),
    ("D3", "is_remote_player(", D3_IS_REMOTE_PLAYER_RE),
    ("D3", "dynamic_cast<*activity_actor", D3_MP_DYNAMIC_CAST_RE),
]

MONITORED_GROUP_PATTERNS: list[tuple[str, str, re.Pattern[str]]] = [
    (
        "G1",
        "G1(total)",
        re.compile("|".join(f"(?:{p.pattern})" for p in G1_PATTERNS.values())),
    ),
    (
        "G2",
        "G2(total)",
        re.compile("|".join(f"(?:{p.pattern})" for p in G2_PATTERNS.values())),
    ),
    (
        "G4",
        "G4(total)",
        re.compile("|".join(f"(?:{p.pattern})" for p in G4_PATTERNS.values())),
    ),
    ("U1", "U1(total)", U1_LEGACY_RE),
    (
        "U2",
        "U2(total)",
        re.compile(f"(?:{U2_RE.pattern})|(?:{U2_PORT_PROBE_RE.pattern})"),
    ),
    ("T1", "T1_legacy(total)", T1_LEGACY_RE),
    ("T1", "T1(total)", T1_RE),
    ("T2", "T2_legacy(total)", T2_LEGACY_RE),
    ("T2", "T2(total)", T2_RE),
]

_MONITORED_TOKENS: frozenset[str] = frozenset(
    tok
    for _, _, pat in MONITORED_SINGLE_PATTERNS
    for tok in IDENT_RE.findall(pat.pattern)
    if len(tok) >= 3
)

_PREEXISTING_VOCAB_CACHE: dict[tuple[str, str, int], frozenset[str]] = {}
_PORT_NAMESPACE_TOKENS: frozenset[str] = frozenset(
    {"ccb", "sim", "prompts", "session", "protocol"}
)
# R4.H-A4: Never exempt port-pointer / scripted-driver probes or U5
# reverse/bridge helpers from R1.
_PORT_PROBE_IDENT_RE = re.compile(
    r"^(?:[a-z0-9_]*_(?:prompt|presentation|bridge)_port|"
    r"active_scripted_prompt_driver|set_scripted_prompt_driver|"
    r"has_interactive_prompt_ports)$"
)


def _load_preexisting_vocab(
    root: Path, base_rev: str, min_count: int = 25
) -> frozenset[str]:
    """Identifiers occurring >= min_count times in src/ at base_rev (excluding
    monitored tokens)."""
    if not base_rev:
        return frozenset()
    cache_key = (str(root), base_rev, min_count)
    cached = _PREEXISTING_VOCAB_CACHE.get(cache_key)
    if cached is not None:
        return cached
    proc = subprocess.run(
        ["git", "archive", "--format=tar", base_rev, "--", "src/"],
        cwd=root,
        stdout=subprocess.PIPE,
        stderr=subprocess.DEVNULL,
        check=False,
    )
    if proc.returncode != 0 or not proc.stdout:
        _PREEXISTING_VOCAB_CACHE[cache_key] = frozenset()
        return frozenset()
    counts: Counter[str] = Counter()
    try:
        with tarfile.open(fileobj=io.BytesIO(proc.stdout), mode="r:") as tf:
            for member in tf.getmembers():
                if not member.isfile():
                    continue
                mp = Path(member.name)
                if mp.suffix not in SOURCE_SUFFIXES:
                    continue
                if "third-party" in mp.parts or "obj-lua" in mp.parts:
                    continue
                fobj = tf.extractfile(member)
                if fobj is None:
                    continue
                raw = fobj.read().decode("utf-8", errors="replace")
                counts.update(IDENT_RE.findall(raw))
    except tarfile.TarError:
        _PREEXISTING_VOCAB_CACHE[cache_key] = frozenset()
        return frozenset()
    vocab = frozenset(
        ident
        for ident, cnt in counts.items()
        if cnt >= min_count and ident not in _MONITORED_TOKENS
    )
    _PREEXISTING_VOCAB_CACHE[cache_key] = vocab
    return vocab


def _load_tracked_port_identifiers(root: Path) -> frozenset[str]:
    """Identifiers declared in L1 sim/prompts & sim/session headers (already
    AST-counted in U4/U5/V1)."""
    idents: set[str] = set(_PORT_NAMESPACE_TOKENS)
    for rel_dir in ("src/sim/prompts", "src/sim/session"):
        hdir = root / rel_dir
        if not hdir.is_dir():
            continue
        for hp in hdir.glob("*.h"):
            try:
                txt = strip_comments_and_strings(
                    hp.read_text(encoding="utf-8", errors="replace")
                )
            except OSError:
                continue
            for tok in IDENT_RE.findall(txt):
                if (
                    len(tok) >= 3 and
                    tok not in _MONITORED_TOKENS and
                    tok not in CPP_NON_NEW_TOKENS and
                    tok not in U5_PROMPT_REVERSE_HELPER_NAMES and
                    not _PORT_PROBE_IDENT_RE.match(tok) and
                    not U5_FORBIDDEN_BRIDGE_RE.match(tok)
                ):
                    idents.add(tok)
    return frozenset(idents)


def _extract_deleted_sim_files_from_patch(patch_text: str) -> set[str]:
    """Return SIM relative paths deleted (+++ /dev/null) in a unified diff
    patch."""
    deleted: set[str] = set()
    old_file: str | None = None
    for line in patch_text.splitlines():
        if line.startswith("diff --git "):
            old_file = None
        elif line.startswith("--- "):
            old_file = _strip_diff_path(line[4:])
        elif line.startswith("+++ "):
            new_file = _strip_diff_path(line[4:])
            if old_file and new_file is None and _is_sim_rel(old_file):
                deleted.add(old_file)
            old_file = None
    return deleted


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
    """Load explicitly approved R1 replacement identifiers from
    behavior-changes.md."""
    if approved_path is None or not approved_path.is_file():
        return set()
    approved: set[str] = set()
    in_r1_section = False
    for raw in approved_path.read_text(
        encoding="utf-8", errors="replace"
    ).splitlines():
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


def _git_show_lines(
    root: Path, rev: str | None, rel_posix: str
) -> list[str] | None:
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
    """Return (minus_by_file, plus_by_file) stripped non-include code lines
    across SIM files."""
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
        nonlocal \
            raw_minus_lines, \
            raw_plus_lines, \
            hunk_old_lines, \
            hunk_new_lines
        if old_file and old_in_sim and (hunk_old_lines or raw_minus_lines):
            old_stripped = (
                _git_show_lines(root, rev_pair[0], old_file)
                if (
                    root is not None and
                    rev_pair is not None and
                    hunk_old_lines
                )
                else None
            )
            if old_stripped is not None:
                m_lines: list[str] = []
                for start, count in hunk_old_lines:
                    for ln in range(
                        start, min(start + count, len(old_stripped) + 1)
                    ):
                        if ln >= 1 and old_stripped[ln - 1].strip():
                            m_lines.append(old_stripped[ln - 1])
                if m_lines:
                    minus_by_file[old_file] = m_lines
            elif raw_minus_lines:
                m_txt = strip_comments_and_strings(
                    "\n".join(
                        ln
                        for ln in raw_minus_lines
                        if not INCLUDE_RE.match(ln)
                    )
                )
                minus_by_file[old_file] = [
                    ln for ln in m_txt.splitlines() if ln.strip()
                ]

        if new_file and new_in_sim and (hunk_new_lines or raw_plus_lines):
            new_stripped = (
                _git_show_lines(root, rev_pair[1], new_file)
                if (
                    root is not None and
                    rev_pair is not None and
                    hunk_new_lines
                )
                else None
            )
            if new_stripped is not None:
                p_lines: list[str] = []
                for start, count in hunk_new_lines:
                    for ln in range(
                        start, min(start + count, len(new_stripped) + 1)
                    ):
                        if ln >= 1 and new_stripped[ln - 1].strip():
                            p_lines.append(new_stripped[ln - 1])
                if p_lines:
                    plus_by_file[new_file] = p_lines
            elif raw_plus_lines:
                p_txt = strip_comments_and_strings(
                    "\n".join(
                        ln for ln in raw_plus_lines if not INCLUDE_RE.match(ln)
                    )
                )
                plus_by_file[new_file] = [
                    ln for ln in p_txt.splitlines() if ln.strip()
                ]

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
        elif (
            new_in_sim and line.startswith("+") and not line.startswith("+++ ")
        ):
            raw_plus_lines.append(line[1:])

    flush_file()
    return minus_by_file, plus_by_file


def resolve_wp_base_commit(
    root: Path,
    explicit_wp_base: str | None = None,
    ratchet_path: Path | None = None,
) -> str:
    """Resolve the cumulative WP start commit per R-Plan v2.2 §4.9 #4."""
    if explicit_wp_base:
        return explicit_wp_base

    rpath = (
        ratchet_path
        if ratchet_path is not None
        else (root / DEFAULT_RATCHET_FILE)
    )
    if rpath.is_file():
        try:
            rdata = json.loads(rpath.read_text(encoding="utf-8"))
            pinned = rdata.get("wp_base_commit")
            if isinstance(pinned, str) and pinned.strip():
                return pinned.strip()
        except (OSError, json.JSONDecodeError):
            pass

    proc = subprocess.run(
        ["git", "log", "--format=%H%x09%s", "-n", "200", "HEAD"],
        cwd=root,
        stdout=subprocess.PIPE,
        stderr=subprocess.DEVNULL,
        text=True,
        errors="replace",
        check=False,
    )
    if proc.returncode != 0:
        return "HEAD~1"

    commits: list[tuple[str, str]] = []
    for raw in proc.stdout.splitlines():
        if "\t" in raw:
            sha, subj = raw.split("\t", 1)
            commits.append((sha.strip(), subj.strip()))
    if not commits:
        return "HEAD~1"

    head_sha, head_subj = commits[0]
    hm = WP_COMMIT_RE.match(head_subj)
    if not hm:
        return commits[1][0] if len(commits) > 1 else head_sha

    wp_family = hm.group(1)
    wp_suffix = hm.group(2).strip()
    if wp_suffix:
        # Ongoing multi-commit WP (e.g. [R4.H-B4c], [R4.2a]): walk back past
        # all commits in wp_family.
        prefix = f"[{wp_family}"
        for sha, subj in commits[1:]:
            if not subj.startswith(prefix):
                return sha
        return commits[-1][0]

    # Whole-WP commit (e.g. [R4.5]): if src/ working tree is dirty, next WP
    # starts at HEAD;
    # otherwise evaluate the just-committed WP against HEAD~1.
    st_proc = subprocess.run(
        ["git", "status", "--porcelain", "--", "src/"],
        cwd=root,
        stdout=subprocess.PIPE,
        stderr=subprocess.DEVNULL,
        text=True,
        errors="replace",
        check=False,
    )
    dirty_lines = [
        ln
        for ln in st_proc.stdout.splitlines()
        if ln.strip() and "obj-lua" not in ln
    ]
    if dirty_lines:
        return head_sha
    return commits[1][0] if len(commits) > 1 else head_sha


def _collect_untracked_sim_plus_lines(root: Path) -> dict[str, list[str]]:
    """Collect stripped non-include code lines for untracked SIM files under
    src/."""
    proc = subprocess.run(
        ["git", "ls-files", "--others", "--exclude-standard", "--", "src/"],
        cwd=root,
        stdout=subprocess.PIPE,
        stderr=subprocess.DEVNULL,
        text=True,
        errors="replace",
        check=False,
    )
    if proc.returncode != 0:
        return {}
    out: dict[str, list[str]] = {}
    for raw in proc.stdout.splitlines():
        rel = raw.strip()
        if not rel or "obj-lua" in rel or not _is_sim_rel(rel):
            continue
        lines = _git_show_lines(root, None, rel)
        if lines:
            non_empty = [ln for ln in lines if ln.strip()]
            if non_empty:
                out[rel] = non_empty
    return out


def analyze_rename_evasion(
    patch_text: str,
    *,
    root: Path | None = None,
    rev_pair: tuple[str, str | None] | None = None,
    extra_plus_by_file: dict[str, list[str]] | None = None,
    approved_identifiers: set[str] | None = None,
    min_deletions: int = 20,
    ratio: float = 0.6,
) -> dict[str, Any]:
    """Inspect SIM diff hunks for G/U/T/D deletion paired with identifier
    substitution."""
    approved = approved_identifiers or set()
    minus_by_file, plus_by_file = extract_changed_sim_code_from_patch(
        patch_text, root=root, rev_pair=rev_pair
    )
    if extra_plus_by_file:
        for fpath, lines in extra_plus_by_file.items():
            if fpath not in plus_by_file:
                plus_by_file[fpath] = list(lines)
            else:
                plus_by_file[fpath] = [*plus_by_file[fpath], *lines]
    all_minus = "\n".join(
        ln for lines in minus_by_file.values() for ln in lines
    )
    all_plus = "\n".join(ln for lines in plus_by_file.values() for ln in lines)
    deleted_sim_files = _extract_deleted_sim_files_from_patch(patch_text)
    preexisting_vocab = (
        _load_preexisting_vocab(root, rev_pair[0])
        if (root is not None and rev_pair is not None and rev_pair[0])
        else frozenset()
    )
    tracked_port_idents = (
        _load_tracked_port_identifiers(root)
        if root is not None
        else frozenset()
    )

    # Top files contributing to each identifier.
    def top_files_for_pattern(
        pat: re.Pattern[str], source_map: dict[str, list[str]]
    ) -> list[dict[str, Any]]:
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

    for group, pat_name, pat in (
        MONITORED_SINGLE_PATTERNS + MONITORED_GROUP_PATTERNS
    ):
        m_cnt = len(pat.findall(all_minus))
        p_cnt = len(pat.findall(all_plus))
        net_del = m_cnt - p_cnt
        if net_del >= min_deletions:
            threshold = math.ceil(net_del * ratio - 1e-9)
            deleted_summary.append(
                {
                    "group": group,
                    "pattern": pat_name,
                    "removed": m_cnt,
                    "added": p_cnt,
                    "net_deleted": net_del,
                    "new_ident_threshold": threshold,
                }
            )
            # Scope candidate replacement identifiers to SIM files that
            # actually deleted `pat`
            # (plus newly added non-port SIM files if any SIM file deleting
            # `pat` was deleted).
            del_files = [
                f
                for f, mlines in minus_by_file.items()
                if len(pat.findall("\n".join(mlines))) >
                len(pat.findall("\n".join(plus_by_file.get(f, []))))
            ]
            scoped_plus_files = [f for f in del_files if f in plus_by_file]
            if any(f in deleted_sim_files for f in del_files):
                scoped_plus_files.extend(
                    f
                    for f in plus_by_file
                    if f not in minus_by_file and
                    not f.startswith(
                        ("src/sim/prompts/", "src/sim/session/")
                    )
                )
            scoped_plus_map = {f: plus_by_file[f] for f in scoped_plus_files}
            scoped_minus_map = {f: minus_by_file[f] for f in del_files}
            sub_plus_idents = Counter(
                IDENT_RE.findall(
                    "\n".join(
                        ln
                        for lines in scoped_plus_map.values()
                        for ln in lines
                    )
                )
            )
            sub_minus_idents = Counter(
                IDENT_RE.findall(
                    "\n".join(
                        ln
                        for lines in scoped_minus_map.values()
                        for ln in lines
                    )
                )
            )
            # Check all newly net-added identifiers >= threshold.
            matches: list[tuple[str, int, int, int]] = []
            for ident, plus_c in sub_plus_idents.items():
                if (
                    ident in CPP_NON_NEW_TOKENS or
                    ident in approved or
                    ident in preexisting_vocab or
                    len(ident) < 3
                ):
                    continue
                if group in ("U1", "U2") and ident in tracked_port_idents:
                    continue
                minus_c = sub_minus_idents.get(ident, 0)
                net_add = plus_c - minus_c
                if net_add >= threshold:
                    matches.append((ident, net_add, plus_c, minus_c))
            matches.sort(key=lambda x: (-x[1], x[0]))
            for ident, net_add, plus_c, minus_c in matches[:10]:
                if (group, ident) in seen_group_ident:
                    continue
                seen_group_ident.add((group, ident))
                ident_pat = re.compile(rf"\b{re.escape(ident)}\b")
                violations.append(
                    {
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
                        "top_deleted_files": top_files_for_pattern(
                            pat, scoped_minus_map
                        ),
                        "top_added_files": top_files_for_pattern(
                            ident_pat, scoped_plus_map
                        ),
                    }
                )

    return {
        "R1": len(violations),
        "passed": len(violations) == 0,
        "deleted_patterns_ge_min": deleted_summary,
        "violations": violations,
    }


def check_wp_rename_evasion(
    root: Path,
    *,
    wp_base: str | None = None,
    diff_spec: str | None = None,
    ratchet_path: Path | None = None,
    approved_path: Path | None = None,
    min_deletions: int = 20,
    ratio: float = 0.6,
) -> dict[str, Any]:
    """Run cumulative WP R1 check against working tree (or explicit --diff
    range)."""
    resolved_root = root.resolve()
    ensure_no_obj_lua(resolved_root)
    appr_path = (
        approved_path
        if approved_path is not None
        else (resolved_root / DEFAULT_APPROVED_FILE)
    )
    approved = load_approved_identifiers(appr_path)

    include_untracked = False
    if diff_spec is not None:
        if "..." in diff_spec:
            left, right = diff_spec.split("...", 1)
            merge_base = subprocess.check_output(
                ["git", "merge-base", left or "HEAD", right or "HEAD"],
                cwd=resolved_root,
                text=True,
                errors="replace",
            ).strip()
            rev_pair: tuple[str, str | None] = (merge_base, right or None)
            effective_base = merge_base
        elif ".." in diff_spec:
            parts = diff_spec.split("..", 1)
            rev_pair = (parts[0] or "HEAD", parts[1] or None)
            effective_base = parts[0] or "HEAD"
        else:
            rev_pair = (diff_spec, None)
            effective_base = diff_spec
            include_untracked = True
        diff_arg = diff_spec
    else:
        effective_base = resolve_wp_base_commit(
            resolved_root,
            explicit_wp_base=wp_base,
            ratchet_path=ratchet_path,
        )
        rev_pair = (effective_base, None)
        diff_arg = effective_base
        include_untracked = True

    patch_text = subprocess.check_output(
        ["git", "diff", "--no-renames", "-U0", diff_arg, "--", "src/"],
        cwd=resolved_root,
        text=True,
        errors="replace",
    )
    extra_plus = (
        _collect_untracked_sim_plus_lines(resolved_root)
        if include_untracked
        else None
    )
    res = analyze_rename_evasion(
        patch_text,
        root=resolved_root,
        rev_pair=rev_pair,
        extra_plus_by_file=extra_plus,
        approved_identifiers=approved,
        min_deletions=min_deletions,
        ratio=ratio,
    )
    res["wp_base"] = effective_base
    res["diff_range"] = (
        diff_arg if diff_spec is not None else f"{effective_base}..WORKTREE"
    )
    return res


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=REPO_ROOT)
    parser.add_argument(
        "--diff",
        default=None,
        help="Explicit git revision range (e.g. A..B). Omit to use cumulative "
        "WP base..worktree (§4.9 #4).",
    )
    parser.add_argument(
        "--wp-base",
        default=None,
        help="Explicit WP start commit for cumulative R1 detection against "
        "working tree.",
    )
    parser.add_argument("--ratchet", type=Path, default=None)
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

    if args.patch_file is not None:
        approved = load_approved_identifiers(approved_path)
        patch_text = args.patch_file.read_text(
            encoding="utf-8", errors="replace"
        )
        res = analyze_rename_evasion(
            patch_text,
            root=None,
            rev_pair=None,
            approved_identifiers=approved,
            min_deletions=args.min_deletions,
            ratio=args.ratio,
        )
        res["wp_base"] = None
        res["diff_range"] = str(args.patch_file)
    else:
        res = check_wp_rename_evasion(
            root,
            wp_base=args.wp_base,
            diff_spec=args.diff,
            ratchet_path=args.ratchet.resolve()
            if args.ratchet is not None
            else None,
            approved_path=approved_path,
            min_deletions=args.min_deletions,
            ratio=args.ratio,
        )

    if args.json:
        print(json.dumps(res, indent=2))
    else:
        print(
            f"R1 Rename Evasion Gate: {(
                'PASSED'
            ) if res['passed'] else 'FAILED'} "
            f"(R1={res['R1']}, range={res.get('diff_range')})"
        )
        for v in res["violations"]:
            print(
                f"  [{v['group']}] {v['deleted_pattern']} "
                f"net_del={v['net_deleted']} "
                f"-> '{v['replacement_identifier']}' net_add={v[(
                    'net_added'
                )]} (threshold={v['threshold']})"
            )
    return 0 if res["passed"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
