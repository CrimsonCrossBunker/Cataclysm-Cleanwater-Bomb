#!/usr/bin/env python3
"""Lua Hook/EOC anti-backsliding and per-mod ratchet helpers for fast gate."""

from __future__ import annotations

import json
from pathlib import Path
import re

try:
    from check_fast_gate_lua_lex import (
        LuaToken,
        blank_lua_comments,
        collect_hook_aliases,
        discover_mod_prefixes,
        extract_table_fields,
        match_require_target,
        normalize_mod_prefix,
        scan_balanced,
        split_top_args,
        tokenize_lua,
        unwrap_string_literal,
    )
except ImportError:  # pragma: no cover
    from tools.agent.check_fast_gate_lua_lex import (
        LuaToken,
        blank_lua_comments,
        collect_hook_aliases,
        discover_mod_prefixes,
        extract_table_fields,
        match_require_target,
        normalize_mod_prefix,
        scan_balanced,
        split_top_args,
        tokenize_lua,
        unwrap_string_literal,
    )

HOOK_ID_RE = re.compile(r"^[a-z0-9_]+:[a-z0-9_]+(?:\.[a-z0-9_]+)+$")
LUA_MACHINE_HASH_RE = re.compile(r"\b[a-z][a-z0-9_]*_[0-9a-f]{12}\b")

LEGACY_EOC_RE = re.compile(
    r"""(?:\b(?:H\.(?:run_eoc|test_eoc|schedule_eoc)|ctx\.vars)\b"""
    r"""|\b(?:E\.(?:run|cond)|COND|EOC)\s*\["""
    r"""|\bH\.set_var\s*\(\s*["']context["']"""
    r"""|\b(?:call_eoc(?:_in_mod)?|schedule_eoc_in_mod|"""
    r"""register_transition_alias|resolve_transition_target|"""
    r"""ccb_hooks_transition)\b"""
    r"""|\btransition\.(?:call_eoc|test_eoc|schedule_eoc)\b"""
    r"""|["'](?:eoc|eoc_glob):)"""
)

MIGRATION_FORBIDDEN_EOC_RE = re.compile(
    r"""(?:\b(?:H\.(?:run_eoc|test_eoc|schedule_eoc|set_var)|ctx\.vars)\b"""
    r"""|\b(?:E\.(?:run|cond)|COND|EOC)\s*\["""
    r"""|\b(?:call_eoc(?:_in_mod)?|schedule_eoc_in_mod|"""
    r"""register_transition_alias|resolve_transition_target|"""
    r"""ccb_hooks_transition)\b"""
    r"""|\btransition\.(?:call_eoc|test_eoc|schedule_eoc)\b)"""
)

RETIRED_MATH_FUNCTION_RE = re.compile(
    r"""\b(?:MathFunction|edit_math_function|define_math_function)\b"""
)

RETIRED_CONTENT_EOC_RE = re.compile(
    r"""(?:\b(?:EffectOnCondition|define_effect_on_condition|"""
    r"""edit_effect_on_condition)\b"""
    r"""|[.:]\s*effect_on_condition\b"""
    r"""|\b(?:type|effect)\s*=\s*["']effect_on_condition["']"""
    r"""|\[\s*["']type["']\s*\]\s*=\s*["']effect_on_condition["']"""
    r"""|\beffect_on_conditions\s*=)"""
)

HOOK_METHODS = frozenset(
    {
        "define",
        "override",
        "wrap",
        "on",
        "emit",
        "call",
        "query",
        "schedule",
        "every",
    }
)

MIGRATION_ALLOWED_TOP_CALLS = frozenset(
    {
        "require",
        "migrate_task_handler",
        "retire_task_handler",
        "migrate_task",
        "migrate_world_every",
        "retire_task",
        "retire_tasks",
        "install_default_migrations",
        "install_rc5_task_migrations",
        "install_retired_shadow_reclaimer_tasks",
        "parse_tripoint_if_string",
        "ipairs",
        "pairs",
        "next",
        "unpack",
    }
)

MIGRATION_ALLOWED_CCB_CHAINS = frozenset(
    {
        "ccb.runtime.migrate_task_handler",
        "ccb.runtime.retire_task_handler",
    }
)

MIGRATION_ALLOWED_TASK_METHODS = frozenset(
    {
        "migrate_task",
        "migrate_world_every",
        "retire_task",
        "retire_tasks",
        "install_default_migrations",
        "install_rc5_task_migrations",
        "install_retired_shadow_reclaimer_tasks",
        "parse_tripoint_if_string",
    }
)


def is_std_task_migrations(rel: str) -> bool:
    return rel == "data/lua/std/task_migrations.lua"


def is_migration_task_handlers(rel: str) -> bool:
    parts = Path(rel).parts
    return (
        len(parts) == 5 and
        parts[0] == "data" and
        parts[1] == "mods" and
        parts[3] == "migrations" and
        parts[4] == "task_handlers.lua"
    )


def _validate_hook_id(
    rel: str,
    line: int,
    hook_id: str,
    method: str,
    valid_prefixes: set[str],
    owning_prefix: str | None,
    errors: list[str],
) -> None:
    if not HOOK_ID_RE.match(hook_id):
        errors.append(
            f"{rel}:{line}: invalid hook ID '{hook_id}' in hooks.{method} "
            "(expected '<prefix>:<domain>.<action>')"
        )
        return
    prefix = hook_id.split(":", 1)[0]
    if prefix not in valid_prefixes:
        errors.append(
            f"{rel}:{line}: unknown/unnormalized hook prefix '{prefix}' "
            f"in hooks.{method} ('{hook_id}')"
        )
        return
    if (
        method == "define" and
        owning_prefix is not None and
        prefix != owning_prefix
    ):
        errors.append(
            f"{rel}:{line}: hooks.define '{hook_id}' must use owning mod "
            f"prefix '{owning_prefix}:'"
        )


def _validate_hook_call_args(
    rel: str,
    start_line: int,
    method: str,
    args: list[list[LuaToken]],
    valid_prefixes: set[str],
    owning_prefix: str | None,
    errors: list[str],
) -> None:
    if not args:
        return
    is_table = bool(
        args[0] and args[0][0].kind == "PUNCT" and args[0][0].value == "{"
    )
    if method in ("define", "every"):
        if is_table:
            fields = extract_table_fields(args[0])
            if method == "define":
                params = fields.get("params")
                is_nil = (
                    params is not None and
                    len(params) == 1 and
                    params[0].kind == "IDENT" and
                    params[0].value == "nil"
                )
                if params is None or is_nil:
                    errors.append(
                        f"{rel}:{start_line}: hooks.define requires a "
                        "non-nil 'params' table"
                    )
            if "id" in fields:
                hook_id = unwrap_string_literal(fields["id"])
                if hook_id is not None:
                    _validate_hook_id(
                        rel, start_line, hook_id, method,
                        valid_prefixes, owning_prefix, errors,
                    )
            return
        if method == "every":
            hook_id = unwrap_string_literal(args[0])
            if hook_id is not None:
                _validate_hook_id(
                    rel, start_line, hook_id, method,
                    valid_prefixes, owning_prefix, errors,
                )
        return
    if method == "schedule":
        if is_table:
            fields = extract_table_fields(args[0])
            if "id" in fields:
                hook_id = unwrap_string_literal(fields["id"])
                if hook_id is not None:
                    _validate_hook_id(
                        rel, start_line, hook_id, method,
                        valid_prefixes, owning_prefix, errors,
                    )
            return
        if len(args) >= 2:
            hook_id = unwrap_string_literal(args[1])
            if hook_id is not None:
                _validate_hook_id(
                    rel, start_line, hook_id, method,
                    valid_prefixes, owning_prefix, errors,
                )
        return
    hook_id = unwrap_string_literal(args[0])
    if hook_id is not None:
        _validate_hook_id(
            rel, start_line, hook_id, method,
            valid_prefixes, owning_prefix, errors,
        )


def check_hook_calls(
    rel: str,
    tokens: list[LuaToken],
    added_lines: set[int] | None,
    valid_prefixes: set[str],
    owning_prefix: str | None,
    errors: list[str],
) -> None:
    """Validate literal hook IDs and required params on changed calls."""
    aliases = collect_hook_aliases(tokens)
    n = len(tokens)
    i = 0
    while i + 3 < n:
        tok = tokens[i]
        is_hook_attr = (
            tok.kind == "IDENT" and
            tok.value in aliases and
            tokens[i + 1].kind == "PUNCT" and
            tokens[i + 1].value == "." and
            tokens[i + 2].kind == "IDENT" and
            tokens[i + 2].value in HOOK_METHODS
        )
        if not is_hook_attr:
            i += 1
            continue
        prev = tokens[i - 1] if i > 0 else None
        is_decl_or_attr = prev is not None and (
            (prev.kind == "IDENT" and prev.value == "function") or
            (prev.kind == "PUNCT" and prev.value in (".", ":"))
        )
        call_tok = tokens[i + 3]
        if (
            is_decl_or_attr or
            call_tok.kind != "PUNCT" or
            call_tok.value not in ("(", "{")
        ):
            i += 1
            continue
        close_ch = ")" if call_tok.value == "(" else "}"
        end_idx = scan_balanced(tokens, i + 3, call_tok.value, close_ch)
        start_line = tok.line
        end_line = tokens[end_idx].line
        if added_lines is None or any(
            start_line <= ln <= end_line for ln in added_lines
        ):
            args = (
                [tokens[i + 3: end_idx + 1]]
                if call_tok.value == "{"
                else split_top_args(tokens[i + 4: end_idx])
            )
            _validate_hook_call_args(
                rel, start_line, tokens[i + 2].value, args,
                valid_prefixes, owning_prefix, errors,
            )
        i += 3


def _collect_dotted_chain(tokens: list[LuaToken], end_idx: int) -> str:
    parts = [tokens[end_idx].value]
    idx = end_idx
    while (
        idx >= 2 and
        tokens[idx - 1].kind == "PUNCT" and
        tokens[idx - 1].value == "." and
        tokens[idx - 2].kind == "IDENT"
    ):
        parts.append(tokens[idx - 2].value)
        idx -= 2
    parts.reverse()
    return ".".join(parts)


def check_migration_task_handlers_file(
    rel: str,
    text: str,
    tokens: list[LuaToken],
    errors: list[str],
) -> None:
    """Enforce that migrations/task_handlers.lua only holds migration rules."""
    for lineno, line in enumerate(blank_lua_comments(text), start=1):
        if MIGRATION_FORBIDDEN_EOC_RE.search(line):
            errors.append(
                f"{rel}:{lineno}: legacy EOC logic forbidden inside "
                "migrations/task_handlers.lua"
            )
    hook_aliases = collect_hook_aliases(tokens)
    ccb_aliases = {"ccb"}
    task_migration_aliases: set[str] = set()
    runtime_aliases: set[str] = set()
    fn_aliases = set(MIGRATION_ALLOWED_TOP_CALLS)
    n = len(tokens)
    func_depth = 0
    brace_depth = 0
    for i, tok in enumerate(tokens):
        if tok.kind == "IDENT":
            if tok.value == "function":
                func_depth += 1
            elif tok.value == "end" and func_depth > 0:
                func_depth -= 1
        elif tok.kind == "PUNCT":
            if tok.value in ("(", "{", "["):
                brace_depth += 1
            elif tok.value in (")", "}", "]") and brace_depth > 0:
                brace_depth -= 1

        req_target = match_require_target(tokens, i)
        if req_target == "ccb":
            ccb_aliases.add(tokens[i + 1].value)
        elif req_target == "std.task_migrations":
            task_migration_aliases.add(tokens[i + 1].value)
        elif req_target == "ccb_hooks_transition":
            errors.append(
                f"{rel}:{tok.line}: obsolete 'ccb_hooks_transition' "
                "forbidden; "
                "use 'std.task_migrations'"
            )
        elif (
            i + 5 < n and
            tok.kind == "IDENT" and
            tok.value == "local" and
            tokens[i + 1].kind == "IDENT" and
            tokens[i + 2].kind == "PUNCT" and
            tokens[i + 2].value == "=" and
            tokens[i + 3].kind == "IDENT"
        ):
            target = tokens[i + 1].value
            rhs = tokens[i + 3].value
            has_dot = (
                tokens[i + 4].kind == "PUNCT" and tokens[i + 4].value == "."
            )
            attr = tokens[i + 5].value if tokens[i + 5].kind == "IDENT" else ""
            if has_dot and rhs in ccb_aliases and attr == "runtime":
                runtime_aliases.add(target)
                if (
                    i + 7 < n and
                    tokens[i + 6].kind == "PUNCT" and
                    tokens[i + 6].value == "." and
                    tokens[i + 7].kind == "IDENT" and
                    tokens[i + 7].value in fn_aliases
                ):
                    fn_aliases.add(target)
            elif has_dot and rhs in runtime_aliases and attr in fn_aliases:
                fn_aliases.add(target)
            elif (
                has_dot and
                rhs in task_migration_aliases and
                attr in MIGRATION_ALLOWED_TASK_METHODS
            ):
                fn_aliases.add(target)

        if tok.kind != "IDENT" or i + 1 >= n:
            continue
        nxt = tokens[i + 1]
        is_call = (nxt.kind == "PUNCT" and nxt.value in ("(", "{")) or (
            nxt.kind == "STRING"
        )
        is_fn_decl = (
            i > 0 and
            tokens[i - 1].kind == "IDENT" and
            tokens[i - 1].value == "function"
        )
        if not is_call or is_fn_decl:
            continue
        chain = _collect_dotted_chain(tokens, i)
        parts = chain.split(".")
        if (
            parts[0] in hook_aliases and
            len(parts) >= 2 and
            parts[1] in HOOK_METHODS
        ):
            errors.append(
                f"{rel}:{tok.line}: hooks.{parts[1]} forbidden in "
                "migrations/task_handlers.lua"
            )
        elif parts[0] in ccb_aliases and len(parts) >= 2:
            norm = ".".join(["ccb", *parts[1:]])
            if norm not in MIGRATION_ALLOWED_CCB_CHAINS:
                errors.append(
                    f"{rel}:{tok.line}: '{norm}' forbidden in "
                    "migrations/task_handlers.lua"
                )
        elif parts[0] in runtime_aliases and len(parts) >= 2:
            norm = ".".join(["ccb.runtime", *parts[1:]])
            if norm not in MIGRATION_ALLOWED_CCB_CHAINS:
                errors.append(
                    f"{rel}:{tok.line}: '{norm}' forbidden in "
                    "migrations/task_handlers.lua"
                )
        elif parts[0] in task_migration_aliases and len(parts) >= 2:
            if parts[1] not in MIGRATION_ALLOWED_TASK_METHODS:
                errors.append(
                    f"{rel}:{tok.line}: task_migrations method '{chain}' "
                    "forbidden in migrations/task_handlers.lua"
                )
        elif func_depth == 0 and brace_depth == 0:
            leaf = parts[-1]
            if leaf not in fn_aliases and chain != "table.unpack":
                errors.append(
                    f"{rel}:{tok.line}: migrations/task_handlers.lua only "
                    "allows migrate_task_handler/retirement rules, "
                    f"got '{chain}'"
                )


def count_legacy_eoc_in_text(text: str) -> int:
    if not LEGACY_EOC_RE.search(text):
        return 0
    total = 0
    for line in blank_lua_comments(text):
        if LEGACY_EOC_RE.search(line):
            total += len(LEGACY_EOC_RE.findall(line))
    return total


def count_legacy_eoc_in_mod(mod_dir: Path) -> int:
    if not mod_dir.is_dir():
        return 0
    total = 0
    for lua_file in sorted(mod_dir.rglob("*.lua")):
        if (
            lua_file.name == "task_handlers.lua" and
            lua_file.parent.name == "migrations"
        ):
            continue
        raw = lua_file.read_bytes()
        if (
            b"H." not in raw and
            b"E." not in raw and
            b"COND" not in raw and
            b"EOC" not in raw and
            b"ctx." not in raw and
            b"eoc:" not in raw and
            b"eoc_glob:" not in raw
        ):
            continue
        total += count_legacy_eoc_in_text(
            raw.decode("utf-8", errors="replace")
        )
    return total


def measure_lua_eoc_ratchet(root: Path) -> dict[str, object]:
    mods: dict[str, int] = {}
    mods_root = root / "data/mods"
    if mods_root.is_dir():
        for mod_dir in sorted(mods_root.iterdir()):
            if mod_dir.is_dir():
                mods[mod_dir.name] = count_legacy_eoc_in_mod(mod_dir)
    helpers: dict[str, int] = {}
    for helper_rel in (
        "data/lua/ccb_lua_idioms.lua",
        "data/lua/ccb_runtime_helpers.lua",
    ):
        hp = root / helper_rel
        if hp.is_file():
            helpers[helper_rel] = count_legacy_eoc_in_text(
                hp.read_text(encoding="utf-8", errors="replace")
            )
    return {
        "mods": mods,
        "lua_helpers": helpers,
    }


def check_lua_eoc_ratchet(
    root: Path, targets: list[str], errors: list[str]
) -> None:
    """Enforce monotonic non-increase for touched mods and helpers."""
    ratchet_path = root / "ai/refactor/ratchet.json"
    if not ratchet_path.is_file():
        return
    try:
        ratchet_data = json.loads(ratchet_path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as exc:
        errors.append(f"ai/refactor/ratchet.json: failed to parse JSON: {exc}")
        return
    lua_ratchet = ratchet_data.get("lua_eoc_ratchet")
    if not isinstance(lua_ratchet, dict):
        return

    mod_caps = lua_ratchet.get("mods") or {}
    helper_caps = lua_ratchet.get("lua_helpers") or {}
    touched_mods: set[str] = set()
    touched_helpers: set[str] = set()
    for rel in targets:
        parts = Path(rel).parts
        if (
            len(parts) >= 4 and
            parts[0] == "data" and
            parts[1] == "mods" and
            rel.endswith(".lua")
        ):
            touched_mods.add(parts[2])
        if rel in helper_caps:
            touched_helpers.add(rel)

    for mod_name in sorted(touched_mods):
        cap = int(mod_caps.get(mod_name, 0))
        cur = count_legacy_eoc_in_mod(root / "data/mods" / mod_name)
        if cur > cap:
            errors.append(
                f"data/mods/{mod_name}: legacy EOC count {cur} exceeds "
                f"ratchet max {cap}"
            )

    for helper_rel in sorted(touched_helpers):
        cap = int(helper_caps[helper_rel])
        hp = root / helper_rel
        cur = (
            count_legacy_eoc_in_text(
                hp.read_text(encoding="utf-8", errors="replace")
            )
            if hp.is_file()
            else 0
        )
        if cur > cap:
            errors.append(
                f"{helper_rel}: legacy EOC count {cur} "
                f"exceeds ratchet max {cap}"
            )


def _check_retired_stage5_lua(
    rel: str, blanked_lines: list[str], errors: list[str]
) -> None:
    for lineno, clean_line in enumerate(blanked_lines, start=1):
        if not clean_line.strip():
            continue
        if RETIRED_MATH_FUNCTION_RE.search(clean_line):
            errors.append(
                f"{rel}:{lineno}: retired MathFunction API is forbidden in Lua"
            )
        if RETIRED_CONTENT_EOC_RE.search(clean_line):
            errors.append(
                f"{rel}:{lineno}: content effect_on_condition definition "
                "is forbidden in Lua"
            )


def check_lua_file(
    rel: str,
    text: str,
    added_diff_lines: list[tuple[int, str]],
    valid_prefixes: set[str],
    dir_to_prefix: dict[str, str],
    errors: list[str],
) -> None:
    """Validate one data/*.lua file against Hook ID and EOC rules."""
    blanked = blank_lua_comments(text)
    _check_retired_stage5_lua(rel, blanked, errors)
    if rel == "data/lua/ccb_hooks_transition.lua":
        errors.append(f"{rel}: obsolete transition bridge file is forbidden")
    if is_migration_task_handlers(rel):
        tokens = tokenize_lua(text)
        check_migration_task_handlers_file(rel, text, tokens, errors)
        return
    if is_std_task_migrations(rel):
        for lineno, line in enumerate(blanked, start=1):
            if MIGRATION_FORBIDDEN_EOC_RE.search(line):
                errors.append(
                    f"{rel}:{lineno}: legacy EOC / transition call forbidden "
                    "inside std/task_migrations.lua"
                )
        return

    for lineno, raw_line in added_diff_lines:
        clean_line = (
            blanked[lineno - 1]
            if 1 <= lineno <= len(blanked)
            else raw_line
        )
        if not clean_line.strip():
            continue
        if LUA_MACHINE_HASH_RE.search(clean_line):
            errors.append(
                f"{rel}:{lineno}: new EOC handler / machine-hashed "
                "identifier pattern forbidden in Lua"
            )
            continue
        if LEGACY_EOC_RE.search(clean_line):
            errors.append(
                f"{rel}:{lineno}: legacy EOC pattern forbidden on "
                "added/modified Lua line"
            )

    parts = Path(rel).parts
    owning_prefix: str | None = None
    if len(parts) >= 4 and parts[0] == "data" and parts[1] == "mods":
        owning_prefix = dir_to_prefix.get(
            parts[2], normalize_mod_prefix(parts[2])
        )

    added_line_set = {lineno for lineno, _ in added_diff_lines}
    tokens = tokenize_lua(text)
    check_hook_calls(
        rel, tokens, added_line_set, valid_prefixes, owning_prefix, errors
    )


__all__ = [
    "check_lua_eoc_ratchet",
    "check_lua_file",
    "discover_mod_prefixes",
    "measure_lua_eoc_ratchet",
]
