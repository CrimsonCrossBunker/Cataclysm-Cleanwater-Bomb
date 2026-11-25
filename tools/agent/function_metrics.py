#!/usr/bin/env python3
"""Measure C++ function length, cyclomatic complexity, class item methods, and item-type dispatch chains.

Uses Python ``libclang`` + ``compile_commands.json`` when available (with optional
mega-PCH acceleration and per-TU disk caching), and falls back to a deterministic
bracket-counting heuristic when ``compile_commands.json`` is absent.
"""

from __future__ import annotations

import argparse
from collections import Counter
from dataclasses import asdict, dataclass, field
import hashlib
import json
import multiprocessing as mp
import os
from pathlib import Path
import re
import shlex
import subprocess
import sys
from typing import Any

try:
    from check_arch_boundaries import (
        ensure_no_obj_lua,
        strip_comments_and_strings,
    )
except ImportError:  # pragma: no cover
    from tools.agent.check_arch_boundaries import (
        ensure_no_obj_lua,
        strip_comments_and_strings,
    )


REPO_ROOT = Path(__file__).resolve().parents[2]
SIM_SKIP_DIRS = frozenset({
    "third-party",
    "lua",
    "sol",
    "chkjson",
    "obj-lua",
    "legacy_frontends",
})
SIM_ENTRY_FILES = frozenset({"src/main.cpp"})
SOURCE_SUFFIXES = frozenset({".h", ".cpp"})

ITEM_UI_METHOD_EXACT = frozenset({
    "info",
    "get_info",
    "color_in_inventory",
})
ITEM_BALLISTIC_METHOD_EXACT = frozenset({
    "gun_dispersion",
    "gun_recoil",
    "gun_damage",
    "gun_range",
    "gun_noise",
    "gun_shot_spread_multiplier",
    "sight_dispersion",
    "effective_dps",
    "damage_adjusted_gun_damage",
    "min_cycle_recoil",
    "gun_skill",
    "gun_type",
    "gun_all_modes",
    "gun_get_mode",
    "gun_current_mode",
    "gun_get_mode_id",
    "gun_set_mode",
    "gun_cycle_mode",
    "firing_mode_blocked",
    "gun_base_weight",
    "get_gun_energy_drain",
    "get_gun_ups_drain",
    "get_gun_bionic_drain",
    "process_gun_cooling",
    "gun_current_mode_id",
})
ITEM_ARMOR_METHOD_EXACT = frozenset({
    "resist",
    "_resist",
    "_environmental_resist",
    "chip_resistance",
    "damage_adjusted_armor_resist",
    "damage_armor_durability",
    "damage_armor_transforms",
    "wind_resist",
    "get_warmth",
    "get_warmth_by_bodypart",
    "get_avg_coverage",
    "get_avg_encumber",
    "get_env_resist",
    "get_base_env_resist_w_filter",
    "armor_made_of",
    "get_thickness",
    "get_coverage",
    "get_encumber",
    "encumber",
})

ITEM_TYPE_PREDICATE_RE = re.compile(
    r"\b(?:"
    r"is_gun|is_gunmod|is_armor|is_pet_armor|is_power_armor|"
    r"is_tool|is_comestible|is_food|is_medication|is_medical_tool|"
    r"is_container|is_food_container|is_watertight_container|is_ammo_container|"
    r"is_magazine|is_ammo|is_book|is_bionic|is_artifact|is_relic|"
    r"is_corpse|is_software|is_seed|is_wheel|is_engine|is_battery|"
    r"is_melee|is_brewable|is_var_veh_part|is_bucket|is_holster|is_bag|"
    r"is_money|is_firearm|is_explosive|is_toolmod|is_armor_plate"
    r")\s*\("
)

COMPLEXITY_TOKEN_RE = re.compile(
    r"\b(?:if|for|while|case|catch)\b|\?|&&|\|\|"
)
CONTROL_KEYWORDS = frozenset({
    "if", "else", "for", "while", "switch", "catch", "do", "try",
})
TYPE_BLOCK_RE = re.compile(r"\b(?:class|struct|enum|union|namespace)\b")
FUNC_SIG_END_RE = re.compile(
    r"\)\s*(?:const\b|noexcept\b|override\b|final\b|volatile\b|&&?|->\s*[^;{]+)*$"
)
FUNC_NAME_RE = re.compile(
    r"([~A-Za-z_][A-Za-z0-9_:]*(?:\s*operator\s*[^\s(]+)?)\s*\("
)
IF_START_RE = re.compile(r"\bif\s*\(")
ELSE_IF_RE = re.compile(r"^\s*else\s+if\s*\(")

CACHE_VERSION = 1


@dataclass
class FunctionMetric:
    path: str
    name: str
    qualified_name: str
    start_line: int
    end_line: int
    body_lines: int
    cyclomatic_complexity: int
    heuristic: bool = False


@dataclass
class DispatchChain:
    path: str
    start_line: int
    end_line: int
    branches: int
    item_type_branches: int
    predicates: list[str] = field(default_factory=list)
    heuristic: bool = False


@dataclass
class ItemClassMetrics:
    method_count: int = 0
    ui_methods: list[str] = field(default_factory=list)
    ballistic_methods: list[str] = field(default_factory=list)
    armor_methods: list[str] = field(default_factory=list)
    heuristic: bool = False

    @property
    def forbidden_method_count(self) -> int:
        return (
            len(self.ui_methods)
            + len(self.ballistic_methods)
            + len(self.armor_methods)
        )


@dataclass
class MetricsResult:
    mode: str
    functions: list[FunctionMetric] = field(default_factory=list)
    dispatch_chains: list[DispatchChain] = field(default_factory=list)
    item_class: ItemClassMetrics = field(default_factory=ItemClassMetrics)
    diagnostics_count: int = 0
    files_scanned: int = 0


def is_sim_path(root: Path, path: Path) -> bool:
    """Return True if path belongs to SIM scope under root/src/."""
    ensure_no_obj_lua(path)
    try:
        rel = path.resolve().relative_to(root.resolve())
    except ValueError:
        return False
    if len(rel.parts) < 2 or rel.parts[0] != "src":
        return False
    if rel.parts[1] in SIM_SKIP_DIRS:
        return False
    if path.suffix not in SOURCE_SUFFIXES:
        return False
    if rel.as_posix() in SIM_ENTRY_FILES:
        return False
    return True


def iter_sim_files(root: Path) -> list[Path]:
    """Return sorted SIM scope .h and .cpp files under root/src/."""
    ensure_no_obj_lua(root)
    src_dir = root / "src"
    if not src_dir.is_dir():
        return []
    files: list[Path] = []
    for path in sorted(src_dir.rglob("*")):
        ensure_no_obj_lua(path)
        if not path.is_file() or path.suffix not in SOURCE_SUFFIXES:
            continue
        rel_parts = path.relative_to(src_dir).parts
        if rel_parts and rel_parts[0] in SIM_SKIP_DIRS:
            continue
        rel_posix = path.relative_to(root).as_posix()
        if rel_posix in SIM_ENTRY_FILES:
            continue
        files.append(path)
    return files


def classify_item_method(name: str) -> str | None:
    """Return 'ui', 'ballistic', or 'armor' if method belongs to forbidden T3 categories."""
    if name in ITEM_UI_METHOD_EXACT or name.endswith("_info"):
        return "ui"
    if name in ITEM_BALLISTIC_METHOD_EXACT:
        return "ballistic"
    if name in ITEM_ARMOR_METHOD_EXACT:
        return "armor"
    return None


def _extract_balanced_parens(text: str, open_idx: int) -> tuple[str, int] | None:
    """Extract substring inside balanced parentheses starting at text[open_idx] == '('."""
    if open_idx < 0 or open_idx >= len(text) or text[open_idx] != "(":
        return None
    depth = 0
    for idx in range(open_idx, len(text)):
        ch = text[idx]
        if ch == "(":
            depth += 1
        elif ch == ")":
            depth -= 1
            if depth == 0:
                return text[open_idx + 1:idx], idx + 1
    return None


def _find_statement_end(text: str, pos: int) -> int:
    """Advance past a C++ statement (either {...} block or ...;) starting at pos."""
    n = len(text)
    while pos < n and text[pos].isspace():
        pos += 1
    if pos >= n:
        return n
    if text[pos] == "{":
        depth = 0
        for idx in range(pos, n):
            if text[idx] == "{":
                depth += 1
            elif text[idx] == "}":
                depth -= 1
                if depth == 0:
                    return idx + 1
        return n
    paren_depth = 0
    brace_depth = 0
    for idx in range(pos, n):
        ch = text[idx]
        if ch == "(":
            paren_depth += 1
        elif ch == ")":
            if paren_depth > 0:
                paren_depth -= 1
        elif ch == "{":
            brace_depth += 1
        elif ch == "}":
            if brace_depth > 0:
                brace_depth -= 1
            elif paren_depth == 0:
                return idx
        elif ch == ";" and paren_depth == 0 and brace_depth == 0:
            return idx + 1
    return n


def _line_of_offset(text: str, offset: int) -> int:
    return text.count("\n", 0, offset) + 1


def find_dispatch_chains_in_code(
    stripped_code: str,
    rel_posix: str,
    heuristic: bool = True,
) -> list[DispatchChain]:
    """Find >=4-branch item-type if/else-if chains in comment/string-stripped code."""
    chains: list[DispatchChain] = []
    pos = 0
    n = len(stripped_code)
    consumed_until = 0
    while pos < n:
        match = IF_START_RE.search(stripped_code, pos)
        if not match:
            break
        if match.start() < consumed_until:
            pos = consumed_until
            continue
        prefix = stripped_code[max(0, match.start() - 16):match.start()]
        if re.search(r"\belse\s+$", prefix):
            pos = match.end()
            continue

        branch_preds: list[str] = []
        branch_count = 0
        item_branches = 0
        chain_start = match.start()
        cur_open = match.end() - 1
        chain_end = match.end()

        while True:
            paren_res = _extract_balanced_parens(stripped_code, cur_open)
            if paren_res is None:
                break
            cond_text, after_cond = paren_res
            branch_count += 1
            preds = ITEM_TYPE_PREDICATE_RE.findall(cond_text)
            if preds:
                item_branches += 1
                branch_preds.extend(preds)
            stmt_end = _find_statement_end(stripped_code, after_cond)
            chain_end = stmt_end
            else_match = ELSE_IF_RE.match(stripped_code[stmt_end:])
            if not else_match:
                break
            cur_open = stmt_end + else_match.end() - 1

        if branch_count >= 4 and item_branches >= 4:
            chains.append(
                DispatchChain(
                    path=rel_posix,
                    start_line=_line_of_offset(stripped_code, chain_start),
                    end_line=_line_of_offset(stripped_code, max(chain_start, chain_end - 1)),
                    branches=branch_count,
                    item_type_branches=item_branches,
                    predicates=sorted(set(branch_preds)),
                    heuristic=heuristic,
                )
            )
            consumed_until = chain_end
            pos = chain_end
        else:
            pos = match.end()
    return chains


def _extract_sig_header(stripped_code: str, brace_pos: int) -> str | None:
    """Check whether '{' at brace_pos opens a function body, returning signature text."""
    start = max(0, brace_pos - 600)
    snippet = stripped_code[start:brace_pos]
    cut = max(snippet.rfind(";"), snippet.rfind("{"), snippet.rfind("}"))
    if cut != -1:
        snippet = snippet[cut + 1:]
    lines = [
        ln for ln in snippet.splitlines()
        if not ln.lstrip().startswith("#")
    ]
    sig = " ".join(ln.strip() for ln in lines if ln.strip())
    if not sig or TYPE_BLOCK_RE.search(sig):
        return None
    paren_depth = 0
    last_close = -1
    for i, ch in enumerate(sig):
        if ch == "(":
            paren_depth += 1
        elif ch == ")" and paren_depth > 0:
            paren_depth -= 1
            if paren_depth == 0:
                last_close = i
    if last_close == -1:
        return None
    tail = sig[last_close + 1:].strip()
    head = sig[:last_close + 1].strip()
    first_word_match = re.match(r"^([A-Za-z_][A-Za-z0-9_]*)\b", head)
    if first_word_match and first_word_match.group(1) in CONTROL_KEYWORDS:
        return None
    if "=" in head and "operator" not in head:
        return None
    if "[" in head and "operator" not in head:
        return None
    if tail and not tail.startswith(":") and not FUNC_SIG_END_RE.search(sig):
        return None
    return head


def measure_file_heuristic(
    path: Path,
    rel_posix: str,
) -> tuple[list[FunctionMetric], list[DispatchChain]]:
    """Measure functions and item-type dispatch chains using bracket-counting heuristic."""
    raw = path.read_text(encoding="utf-8", errors="replace")
    stripped = strip_comments_and_strings(raw)
    functions: list[FunctionMetric] = []

    n = len(stripped)
    brace_stack: list[tuple[int, str | None]] = []
    i = 0
    in_preproc = False
    line_no = 1
    while i < n:
        ch = stripped[i]
        if ch == "\n":
            in_preproc = False
            line_no += 1
            i += 1
            continue
        if ch == "#" and (i == 0 or stripped[i - 1] == "\n"):
            in_preproc = True
            i += 1
            continue
        if in_preproc:
            if ch == "\\" and i + 1 < n and stripped[i + 1] == "\n":
                line_no += 1
                i += 2
                continue
            i += 1
            continue
        if ch == "{":
            sig: str | None = None
            inside_fn = any(item[1] is not None for item in brace_stack)
            if not inside_fn:
                sig = _extract_sig_header(stripped, i)
            brace_stack.append((i, sig))
        elif ch == "}" and brace_stack:
            open_pos, sig = brace_stack.pop()
            if sig is not None:
                start_line = _line_of_offset(stripped, open_pos)
                end_line = line_no
                body_lines = max(1, end_line - start_line + 1)
                body_text = stripped[open_pos:i + 1]
                complexity = 1 + len(COMPLEXITY_TOKEN_RE.findall(body_text))
                name_match = FUNC_NAME_RE.findall(sig)
                qname = name_match[-1].strip() if name_match else "<anonymous>"
                short_name = qname.split("::")[-1]
                functions.append(
                    FunctionMetric(
                        path=rel_posix,
                        name=short_name,
                        qualified_name=qname,
                        start_line=start_line,
                        end_line=end_line,
                        body_lines=body_lines,
                        cyclomatic_complexity=complexity,
                        heuristic=True,
                    )
                )
        i += 1

    chains = find_dispatch_chains_in_code(stripped, rel_posix, heuristic=True)
    return functions, chains


def count_item_methods_heuristic(item_h: Path) -> ItemClassMetrics:
    """Fallback heuristic counter for class item method declarations in item.h."""
    if not item_h.is_file():
        return ItemClassMetrics(heuristic=True)
    raw = item_h.read_text(encoding="utf-8", errors="replace")
    stripped = strip_comments_and_strings(raw)
    m = re.search(r"\bclass\s+item\b[^{;]*\{", stripped)
    if not m:
        return ItemClassMetrics(heuristic=True)

    start = m.end() - 1
    depth = 0
    end = len(stripped)
    for idx in range(start, len(stripped)):
        if stripped[idx] == "{":
            depth += 1
        elif stripped[idx] == "}":
            depth -= 1
            if depth == 0:
                end = idx
                break
    body = stripped[start + 1:end]

    method_names: list[str] = []
    cur: list[str] = []
    bdepth = 0
    pdepth = 0
    idx = 0
    while idx < len(body):
        ch = body[idx]
        if ch == "(":
            pdepth += 1
            cur.append(ch)
        elif ch == ")":
            pdepth = max(0, pdepth - 1)
            cur.append(ch)
        elif ch == "{":
            if bdepth == 0 and pdepth == 0:
                stmt = "".join(cur).strip()
                cur.clear()
                if "(" in stmt and not TYPE_BLOCK_RE.search(stmt):
                    nm = FUNC_NAME_RE.findall(stmt)
                    if nm:
                        method_names.append(nm[-1].split("::")[-1])
            bdepth += 1
        elif ch == "}":
            bdepth = max(0, bdepth - 1)
            if bdepth == 0:
                cur.clear()
        elif ch == ";" and bdepth == 0 and pdepth == 0:
            stmt = "".join(cur).strip()
            cur.clear()
            if (
                "(" in stmt
                and not stmt.startswith(("friend ", "using ", "typedef "))
                and not TYPE_BLOCK_RE.search(stmt)
            ):
                nm = FUNC_NAME_RE.findall(stmt)
                if nm:
                    method_names.append(nm[-1].split("::")[-1])
        elif bdepth == 0:
            cur.append(ch)
        idx += 1

    ui_methods: list[str] = []
    ballistic_methods: list[str] = []
    armor_methods: list[str] = []
    for name in method_names:
        cat = classify_item_method(name)
        if cat == "ui":
            ui_methods.append(name)
        elif cat == "ballistic":
            ballistic_methods.append(name)
        elif cat == "armor":
            armor_methods.append(name)

    return ItemClassMetrics(
        method_count=len(method_names),
        ui_methods=ui_methods,
        ballistic_methods=ballistic_methods,
        armor_methods=armor_methods,
        heuristic=True,
    )


def _clang_resource_dir() -> str | None:
    try:
        out = subprocess.check_output(
            ["clang", "-print-resource-dir"],
            stderr=subprocess.DEVNULL,
            text=True,
        ).strip()
        return out or None
    except (OSError, subprocess.CalledProcessError):
        return None


def _sanitize_compile_args(
    raw_args: list[str],
    source_file: str,
    resource_dir: str | None,
) -> list[str]:
    args: list[str] = []
    if resource_dir:
        args.extend(["-resource-dir", resource_dir])
    args.append("-Wno-unknown-warning-option")
    skip_next = False
    src_norm = os.path.normpath(source_file)
    for token in raw_args:
        if skip_next:
            skip_next = False
            continue
        if token == "-o":
            skip_next = True
            continue
        if token == "-c":
            continue
        if os.path.normpath(token) == src_norm:
            continue
        if token == "-Werror" or token.startswith("-Werror="):
            continue
        args.append(token)
    return args


def _pch_signature(args: list[str]) -> tuple[str, ...]:
    """Return subset of flags that must match for Clang PCH reuse."""
    sig: list[str] = []
    i = 0
    while i < len(args):
        tok = args[i]
        if tok.startswith(("-D", "-U", "-std=", "-I", "-isystem")):
            sig.append(tok)
            if tok in ("-D", "-U", "-I", "-isystem") and i + 1 < len(args):
                i += 1
                sig.append(args[i])
        elif tok in ("-fsigned-char", "-funsigned-char", "-mcx16"):
            sig.append(tok)
        i += 1
    return tuple(sorted(sig))


def _prepare_mega_pch(
    root: Path,
    cache_dir: Path,
    tu_items: list[tuple[str, list[str]]],
) -> tuple[Path | None, tuple[str, ...] | None]:
    """Build a reusable Clang PCH for the modal compile flag set when beneficial."""
    pch_header = root / "pch" / "main-pch.hpp"
    if len(tu_items) < 20 or not pch_header.is_file():
        return None, None
    sig_counts = Counter(_pch_signature(args) for _, args in tu_items)
    if not sig_counts:
        return None, None
    modal_sig, modal_count = sig_counts.most_common(1)[0]
    if modal_count < 10:
        return None, None
    sample_args = next(
        args for _, args in tu_items if _pch_signature(args) == modal_sig
    )

    extra_headers = [
        "pch/main-pch.hpp",
        "game.h",
        "map.h",
        "character.h",
        "item.h",
        "vehicle.h",
        "monster.h",
        "npc.h",
        "json.h",
        "output.h",
    ]
    existing_headers = [
        h for h in extra_headers
        if (root / h).is_file() or (root / "src" / h).is_file()
    ]
    if not existing_headers:
        return None, None

    mega_hpp = cache_dir / ".function_metrics_pch.hpp"
    mega_pch = cache_dir / ".function_metrics_pch.pch"
    content = "".join(f'#include "{h}"\n' for h in existing_headers)
    sig_hash = hashlib.sha256(
        (content + "\0" + "\0".join(modal_sig)).encode("utf-8")
    ).hexdigest()[:16]
    sig_marker = cache_dir / ".function_metrics_pch.sig"

    if (
        mega_pch.is_file()
        and sig_marker.is_file()
        and sig_marker.read_text(encoding="utf-8").strip() == sig_hash
    ):
        pch_mtime = mega_pch.stat().st_mtime_ns
        stale = False
        for h in existing_headers:
            cand = (root / h) if (root / h).is_file() else (root / "src" / h)
            if cand.stat().st_mtime_ns > pch_mtime:
                stale = True
                break
        if not stale:
            return mega_pch, modal_sig

    cache_dir.mkdir(parents=True, exist_ok=True)
    mega_hpp.write_text(content, encoding="utf-8")
    cmd = [
        "clang++",
        "-x",
        "c++-header",
        *sample_args,
        f"-I{root}",
        str(mega_hpp),
        "-o",
        str(mega_pch),
    ]
    try:
        subprocess.run(
            cmd,
            cwd=root,
            check=True,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )
        sig_marker.write_text(sig_hash + "\n", encoding="utf-8")
        return mega_pch, modal_sig
    except (OSError, subprocess.CalledProcessError):
        return None, None


def _qualified_name(cursor: Any) -> str:
    parts: list[str] = []
    cur = cursor
    while cur is not None and cur.kind.name != "TRANSLATION_UNIT":
        if cur.spelling:
            parts.append(cur.spelling)
        cur = cur.semantic_parent
    return "::".join(reversed(parts)) if parts else (cursor.spelling or "")


def _count_cyclomatic_complexity(compound_cursor: Any, ci: Any) -> int:
    branch_kinds = {
        ci.CursorKind.IF_STMT,
        ci.CursorKind.FOR_STMT,
        ci.CursorKind.CXX_FOR_RANGE_STMT,
        ci.CursorKind.WHILE_STMT,
        ci.CursorKind.DO_STMT,
        ci.CursorKind.CASE_STMT,
        ci.CursorKind.CONDITIONAL_OPERATOR,
        ci.CursorKind.CXX_CATCH_STMT,
    }
    land = getattr(getattr(ci, "BinaryOperator", None), "LAnd", None)
    lor = getattr(getattr(ci, "BinaryOperator", None), "LOr", None)
    complexity = 1
    stack = [compound_cursor]
    while stack:
        node = stack.pop()
        kind = node.kind
        if kind in branch_kinds:
            complexity += 1
        elif kind == ci.CursorKind.BINARY_OPERATOR:
            if land is not None and hasattr(node, "binary_operator"):
                if node.binary_operator in (land, lor):
                    complexity += 1
        stack.extend(node.get_children())
    return complexity


def _extract_item_class_from_tu(
    tu: Any,
    item_h_resolved: Path,
    ci: Any,
) -> ItemClassMetrics | None:
    target = str(item_h_resolved)
    method_kinds = {
        ci.CursorKind.CXX_METHOD,
        ci.CursorKind.CONSTRUCTOR,
        ci.CursorKind.DESTRUCTOR,
        ci.CursorKind.FUNCTION_TEMPLATE,
        ci.CursorKind.CONVERSION_FUNCTION,
    }
    for cursor in tu.cursor.get_children():
        if (
            cursor.kind == ci.CursorKind.CLASS_DECL
            and cursor.spelling == "item"
            and cursor.is_definition()
            and cursor.location.file is not None
            and os.path.normpath(cursor.location.file.name) == target
        ):
            methods = [
                ch for ch in cursor.get_children()
                if ch.kind in method_kinds
            ]
            ui_methods: list[str] = []
            ballistic_methods: list[str] = []
            armor_methods: list[str] = []
            for m in methods:
                cat = classify_item_method(m.spelling)
                if cat == "ui":
                    ui_methods.append(m.spelling)
                elif cat == "ballistic":
                    ballistic_methods.append(m.spelling)
                elif cat == "armor":
                    armor_methods.append(m.spelling)
            return ItemClassMetrics(
                method_count=len(methods),
                ui_methods=ui_methods,
                ballistic_methods=ballistic_methods,
                armor_methods=armor_methods,
                heuristic=False,
            )
    return None


def _extract_if_chains_from_subtree(
    root_cursor: Any,
    rel_posix: str,
    fname_norm: str,
    ci: Any,
    file_text_cache: dict[str, str],
) -> list[DispatchChain]:
    """Extract >=4-branch item-type IF_STMT chains inside a single SIM function/subtree."""
    chains: list[DispatchChain] = []
    visited_ifs: set[tuple[int, int]] = set()

    def get_stripped_lines(abs_file: str) -> list[str]:
        if abs_file not in file_text_cache:
            raw = Path(abs_file).read_text(encoding="utf-8", errors="replace")
            file_text_cache[abs_file] = strip_comments_and_strings(raw)
        return file_text_cache[abs_file].splitlines()

    def slice_cond_text(if_cursor: Any, abs_file: str) -> str:
        children = list(if_cursor.get_children())
        if len(children) < 2:
            return ""
        has_else = len(children) >= 3 and (
            children[-1].kind == ci.CursorKind.IF_STMT
            or len(children) == 4
            or children[0].kind not in (ci.CursorKind.DECL_STMT, ci.CursorKind.NULL_STMT)
        )
        cond_cursor = children[-3] if (has_else and len(children) >= 4) else (
            children[1] if (not has_else and len(children) >= 3) else children[0]
        )
        sl = cond_cursor.extent.start.line
        sc = cond_cursor.extent.start.column
        el = cond_cursor.extent.end.line
        ec = cond_cursor.extent.end.column
        lines = get_stripped_lines(abs_file)
        if sl < 1 or el > len(lines):
            return ""
        if sl == el:
            return lines[sl - 1][max(0, sc - 1):max(0, ec - 1)]
        parts = [lines[sl - 1][max(0, sc - 1):]]
        for ln in range(sl + 1, el):
            parts.append(lines[ln - 1])
        parts.append(lines[el - 1][:max(0, ec - 1)])
        return "\n".join(parts)

    stack = [root_cursor]
    while stack:
        node = stack.pop()
        if node.kind == ci.CursorKind.IF_STMT:
            key = (node.extent.start.line, node.extent.start.column)
            if key not in visited_ifs:
                chain_nodes: list[Any] = []
                cur = node
                while cur is not None and cur.kind == ci.CursorKind.IF_STMT:
                    visited_ifs.add((cur.extent.start.line, cur.extent.start.column))
                    chain_nodes.append(cur)
                    ch = list(cur.get_children())
                    if len(ch) >= 3 and ch[-1].kind == ci.CursorKind.IF_STMT:
                        cur = ch[-1]
                    else:
                        cur = None
                if len(chain_nodes) >= 4:
                    preds: list[str] = []
                    item_branches = 0
                    for br in chain_nodes:
                        cond_txt = slice_cond_text(br, fname_norm)
                        found = ITEM_TYPE_PREDICATE_RE.findall(cond_txt)
                        if found:
                            item_branches += 1
                            preds.extend(found)
                    if item_branches >= 4:
                        chains.append(
                            DispatchChain(
                                path=rel_posix,
                                start_line=chain_nodes[0].extent.start.line,
                                end_line=chain_nodes[-1].extent.end.line,
                                branches=len(chain_nodes),
                                item_type_branches=item_branches,
                                predicates=sorted(set(preds)),
                                heuristic=False,
                            )
                        )
        stack.extend(node.get_children())
    return chains


_WORKER_INDEX: Any = None


def _parse_tu_worker(task: tuple[Any, ...]) -> dict[str, Any]:
    """Worker entry point to parse one TU with libclang and extract AST metrics."""
    global _WORKER_INDEX
    import clang.cindex as ci

    (
        root_str,
        file_str,
        rel_posix,
        args,
        pch_path_str,
        item_h_str,
        own_and_stem_only,
    ) = task
    if _WORKER_INDEX is None:
        _WORKER_INDEX = ci.Index.create()

    root = Path(root_str).resolve()
    file_norm = os.path.normpath(file_str)
    file_stem = Path(file_norm).stem
    parse_args = list(args)
    tu = None
    if pch_path_str:
        try:
            tu = _WORKER_INDEX.parse(
                file_str,
                args=[*parse_args, "-include-pch", pch_path_str],
                options=ci.TranslationUnit.PARSE_INCOMPLETE,
            )
        except ci.TranslationUnitLoadError:
            tu = None
    if tu is None:
        tu = _WORKER_INDEX.parse(
            file_str,
            args=parse_args,
            options=ci.TranslationUnit.PARSE_INCOMPLETE,
        )

    diags = sum(1 for d in tu.diagnostics if d.severity >= 3)
    fn_kinds = {
        ci.CursorKind.FUNCTION_DECL,
        ci.CursorKind.CXX_METHOD,
        ci.CursorKind.CONSTRUCTOR,
        ci.CursorKind.DESTRUCTOR,
        ci.CursorKind.FUNCTION_TEMPLATE,
        ci.CursorKind.CONVERSION_FUNCTION,
    }

    functions: list[dict[str, Any]] = []
    chains: list[DispatchChain] = []
    seen_fn: set[tuple[str, int, int, str]] = set()
    file_text_cache: dict[str, str] = {}
    sim_cache: dict[str, str | None] = {}

    def sim_rel_for(loc_file: Any) -> tuple[str, str] | None:
        if loc_file is None:
            return None
        fname = os.path.normpath(loc_file.name)
        if fname not in sim_cache:
            fpath = Path(fname)
            if is_sim_path(root, fpath):
                sim_cache[fname] = fpath.resolve().relative_to(root).as_posix()
            else:
                sim_cache[fname] = None
        rel = sim_cache[fname]
        return (fname, rel) if rel is not None else None

    # Only recurse into top-level / namespace / class declarations located in SIM scope.
    stack = list(tu.cursor.get_children())
    while stack:
        cursor = stack.pop()
        sim_info = sim_rel_for(cursor.location.file)
        if sim_info is None:
            continue
        fname, frel = sim_info
        if own_and_stem_only and fname != file_norm and Path(fname).stem != file_stem:
            continue
        if cursor.kind in fn_kinds and cursor.is_definition():
            compound = None
            for ch in cursor.get_children():
                if ch.kind == ci.CursorKind.COMPOUND_STMT:
                    compound = ch
                    break
            if compound is not None:
                sline = compound.extent.start.line
                eline = compound.extent.end.line
                body_lines = max(1, eline - sline + 1)
                qname = _qualified_name(cursor)
                fn_key = (frel, sline, eline, qname)
                if fn_key not in seen_fn:
                    seen_fn.add(fn_key)
                    cc = _count_cyclomatic_complexity(compound, ci)
                    functions.append(
                        {
                            "path": frel,
                            "name": cursor.spelling,
                            "qualified_name": qname,
                            "start_line": sline,
                            "end_line": eline,
                            "body_lines": body_lines,
                            "cyclomatic_complexity": cc,
                            "heuristic": False,
                        }
                    )
                    chains.extend(
                        _extract_if_chains_from_subtree(
                            compound,
                            frel,
                            fname,
                            ci,
                            file_text_cache,
                        )
                    )
            continue
        if cursor.kind in (
            ci.CursorKind.NAMESPACE,
            ci.CursorKind.CLASS_DECL,
            ci.CursorKind.STRUCT_DECL,
            ci.CursorKind.CLASS_TEMPLATE,
            ci.CursorKind.LINKAGE_SPEC,
        ):
            stack.extend(cursor.get_children())

    item_class_dict: dict[str, Any] | None = None
    if item_h_str and os.path.normpath(file_str).endswith("item.cpp"):
        ic = _extract_item_class_from_tu(tu, Path(item_h_str), ci)
        if ic is not None:
            item_class_dict = asdict(ic)

    includes: list[list[Any]] = []
    seen_inc: set[str] = set()
    for inc in tu.get_includes():
        inc_path = os.path.normpath(inc.include.name)
        if inc_path in seen_inc:
            continue
        seen_inc.add(inc_path)
        try:
            st = os.stat(inc_path)
            includes.append([inc_path, st.st_mtime_ns, st.st_size])
        except OSError:
            pass

    src_st = os.stat(file_str)
    return {
        "rel_posix": rel_posix,
        "source_stat": [src_st.st_mtime_ns, src_st.st_size],
        "includes": includes,
        "functions": functions,
        "dispatch_chains": [asdict(c) for c in chains],
        "item_class": item_class_dict,
        "diagnostics": diags,
    }


def _cache_entry_valid(entry: dict[str, Any], file_path: Path, args_hash: str) -> bool:
    if entry.get("args_hash") != args_hash:
        return False
    try:
        st = os.stat(file_path)
    except OSError:
        return False
    if [st.st_mtime_ns, st.st_size] != entry.get("source_stat"):
        return False
    for inc_path, mtime_ns, size in entry.get("includes", []):
        try:
            ist = os.stat(inc_path)
        except OSError:
            return False
        if ist.st_mtime_ns != mtime_ns or ist.st_size != size:
            return False
    return True


def _load_compile_commands_entries(
    root: Path,
    compile_commands: Path,
    files: list[Path] | None,
) -> list[tuple[str, str, list[str]]]:
    data = json.loads(compile_commands.read_text(encoding="utf-8"))
    res_dir = _clang_resource_dir()
    filter_set = {str(p.resolve()) for p in files} if files is not None else None
    seen: set[str] = set()
    entries: list[tuple[str, str, list[str]]] = []
    root_resolved = root.resolve()

    for item in data:
        raw_file = item.get("file", "")
        directory = item.get("directory", str(compile_commands.parent))
        fpath = Path(raw_file)
        if not fpath.is_absolute():
            fpath = Path(directory) / fpath
        fpath = fpath.resolve()
        fstr = str(fpath)
        if fstr in seen or not fpath.is_file():
            continue
        if filter_set is not None:
            if fstr not in filter_set:
                continue
        elif not is_sim_path(root_resolved, fpath):
            continue
        seen.add(fstr)
        if "arguments" in item and isinstance(item["arguments"], list):
            raw_tokens = list(item["arguments"])[1:]
        else:
            raw_tokens = shlex.split(item.get("command", ""))[1:]
        args = _sanitize_compile_args(raw_tokens, raw_file, res_dir)
        try:
            rel_posix = fpath.relative_to(root_resolved).as_posix()
        except ValueError:
            rel_posix = fstr
        entries.append((fstr, rel_posix, args))
    return entries


def measure_repository(
    root: Path,
    compile_commands: Path | None = None,
    files: list[Path] | None = None,
    use_cache: bool = True,
    workers: int | None = None,
) -> MetricsResult:
    """Measure function metrics across SIM scope via libclang or heuristic fallback."""
    resolved_root = root.resolve()
    ensure_no_obj_lua(resolved_root)

    if compile_commands is not None and compile_commands.is_file():
        try:
            import clang.cindex as _ci  # noqa: F401
        except ImportError:
            compile_commands = None

    if compile_commands is None or not compile_commands.is_file():
        target_files = (
            [p.resolve() for p in files]
            if files is not None
            else iter_sim_files(resolved_root)
        )
        all_funcs: list[FunctionMetric] = []
        all_chains: list[DispatchChain] = []
        for path in target_files:
            try:
                rel = path.relative_to(resolved_root).as_posix()
            except ValueError:
                rel = path.as_posix()
            fns, chs = measure_file_heuristic(path, rel)
            all_funcs.extend(fns)
            all_chains.extend(chs)
        item_metrics = count_item_methods_heuristic(resolved_root / "src" / "item.h")
        all_funcs.sort(key=lambda f: (-f.body_lines, f.path, f.start_line))
        all_chains.sort(key=lambda c: (-c.branches, c.path, c.start_line))
        return MetricsResult(
            mode="heuristic",
            functions=all_funcs,
            dispatch_chains=all_chains,
            item_class=item_metrics,
            diagnostics_count=0,
            files_scanned=len(target_files),
        )

    entries = _load_compile_commands_entries(resolved_root, compile_commands, files)
    cache_path = compile_commands.parent / ".function_metrics_cache.json"
    cache_data: dict[str, Any] = {"version": CACHE_VERSION, "entries": {}}
    if use_cache and cache_path.is_file():
        try:
            loaded = json.loads(cache_path.read_text(encoding="utf-8"))
            if loaded.get("version") == CACHE_VERSION and isinstance(loaded.get("entries"), dict):
                cache_data = loaded
        except (OSError, json.JSONDecodeError):
            pass

    cached_entries: dict[str, Any] = cache_data["entries"]
    pending: list[tuple[str, str, list[str], str]] = []
    tu_results: list[dict[str, Any]] = []

    for fstr, rel_posix, args in entries:
        args_hash = hashlib.sha256("\0".join(args).encode("utf-8")).hexdigest()[:16]
        centry = cached_entries.get(rel_posix) if use_cache else None
        if isinstance(centry, dict) and _cache_entry_valid(centry, Path(fstr), args_hash):
            tu_results.append(centry)
        else:
            pending.append((fstr, rel_posix, args, args_hash))

    item_h = resolved_root / "src" / "item.h"
    item_h_str = str(item_h) if item_h.is_file() else ""

    if pending:
        pch_path, pch_sig = _prepare_mega_pch(
            resolved_root,
            compile_commands.parent,
            [(fstr, args) for fstr, _, args, _ in pending],
        )
        own_and_stem_only = len(pending) >= 20
        worker_tasks = []
        for fstr, rel_posix, args, _ in pending:
            use_pch = (
                str(pch_path)
                if pch_path is not None and pch_sig == _pch_signature(args)
                else ""
            )
            worker_tasks.append(
                (str(resolved_root), fstr, rel_posix, args, use_pch, item_h_str, own_and_stem_only)
            )
        n_workers = workers or min(2, os.cpu_count() or 2, len(worker_tasks))
        if n_workers <= 1 or len(worker_tasks) == 1:
            new_results = [_parse_tu_worker(t) for t in worker_tasks]
        else:
            ctx = mp.get_context("spawn")
            with ctx.Pool(processes=n_workers) as pool:
                new_results = pool.map(_parse_tu_worker, worker_tasks)
        for (_, rel_posix, _, args_hash), res in zip(pending, new_results):
            res["args_hash"] = args_hash
            cached_entries[rel_posix] = res
            tu_results.append(res)
        if use_cache:
            try:
                cache_path.write_text(
                    json.dumps(cache_data),
                    encoding="utf-8",
                )
            except OSError:
                pass

    fn_map: dict[tuple[str, int, int, str], FunctionMetric] = {}
    chain_map: dict[tuple[str, int, int], DispatchChain] = {}
    item_class: ItemClassMetrics | None = None
    total_diags = 0

    for res in tu_results:
        total_diags += int(res.get("diagnostics", 0))
        for fn in res.get("functions", []):
            key = (
                fn["path"],
                int(fn["start_line"]),
                int(fn["end_line"]),
                fn["qualified_name"],
            )
            if key not in fn_map:
                fn_map[key] = FunctionMetric(**fn)
        for ch in res.get("dispatch_chains", []):
            ckey = (ch["path"], int(ch["start_line"]), int(ch["end_line"]))
            if ckey not in chain_map:
                chain_map[ckey] = DispatchChain(**ch)
        if item_class is None and isinstance(res.get("item_class"), dict):
            item_class = ItemClassMetrics(**res["item_class"])

    if item_class is None:
        item_class = count_item_methods_heuristic(item_h)

    functions = sorted(
        fn_map.values(),
        key=lambda f: (-f.body_lines, f.path, f.start_line),
    )
    chains = sorted(
        chain_map.values(),
        key=lambda c: (-c.branches, c.path, c.start_line),
    )
    return MetricsResult(
        mode="libclang",
        functions=functions,
        dispatch_chains=chains,
        item_class=item_class,
        diagnostics_count=total_diags,
        files_scanned=len(entries),
    )


def result_to_dict(res: MetricsResult) -> dict[str, Any]:
    ge_300 = [f for f in res.functions if f.body_lines >= 300]
    ge_150 = [f for f in res.functions if f.body_lines >= 150]
    return {
        "mode": res.mode,
        "files_scanned": res.files_scanned,
        "diagnostics_count": res.diagnostics_count,
        "summary": {
            "total_functions": len(res.functions),
            "functions_ge_300": len(ge_300),
            "functions_ge_150": len(ge_150),
            "max_cyclomatic_complexity": max(
                (f.cyclomatic_complexity for f in res.functions), default=0
            ),
            "item_class_method_count": res.item_class.method_count,
            "item_class_forbidden_methods": res.item_class.forbidden_method_count,
            "item_type_dispatch_chains_ge_4": len(res.dispatch_chains),
        },
        "item_class": {
            "method_count": res.item_class.method_count,
            "ui_methods": res.item_class.ui_methods,
            "ballistic_methods": res.item_class.ballistic_methods,
            "armor_methods": res.item_class.armor_methods,
            "heuristic": res.item_class.heuristic,
        },
        "top_functions": [asdict(f) for f in res.functions[:20]],
        "dispatch_chains": [asdict(c) for c in res.dispatch_chains[:20]],
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=REPO_ROOT)
    parser.add_argument("--compile-commands", type=Path, default=None)
    parser.add_argument("--files", nargs="*", type=Path, default=None)
    parser.add_argument("--no-cache", action="store_true")
    parser.add_argument("--workers", type=int, default=None)
    parser.add_argument("--json", action="store_true")
    args = parser.parse_args()

    res = measure_repository(
        args.root.resolve(),
        compile_commands=args.compile_commands.resolve() if args.compile_commands else None,
        files=[p.resolve() for p in args.files] if args.files else None,
        use_cache=not args.no_cache,
        workers=args.workers,
    )
    if args.json:
        print(json.dumps(result_to_dict(res), indent=2))
    else:
        d = result_to_dict(res)
        s = d["summary"]
        print(
            f"function_metrics mode={d['mode']} files={d['files_scanned']} "
            f"funcs={s['total_functions']} >=300={s['functions_ge_300']} "
            f">=150={s['functions_ge_150']} max_cc={s['max_cyclomatic_complexity']} "
            f"item_methods={s['item_class_method_count']} "
            f"item_forbidden={s['item_class_forbidden_methods']} "
            f"dispatch_chains={s['item_type_dispatch_chains_ge_4']}"
        )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
