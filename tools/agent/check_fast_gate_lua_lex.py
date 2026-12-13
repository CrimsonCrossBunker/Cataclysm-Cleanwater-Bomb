#!/usr/bin/env python3
"""Lua lexical helpers and official mod prefix normalization for fast gate."""

from __future__ import annotations

from dataclasses import dataclass
import json
from pathlib import Path
import re

MOD_LUA_ID_RE = re.compile(r"""\bid\s*=\s*["']([^"']+)["']""")

OFFICIAL_MOD_PREFIX_MAP: dict[str, str] = {
    "ccb": "dda",
    "mindovermatter": "mom",
    "xedra_evolved": "xedra",
    "aftershock_exoplanet": "aftershock_exoplanet",
    "bombastic_perks": "bombastic_perks",
    "Isolation_Protocol": "isolation_protocol",
    "desertpack": "desert_region",
    "perk_melee_system": "perk_melee",
    "xedra_evolved_innawoods": "xedrawood",
}

KNOWN_MOD_DIR_PREFIXES: dict[str, str] = {
    "Backrooms": "backrooms",
    "BombasticPerks": "bombastic_perks",
    "CrazyCataclysm": "crazy_cataclysm",
    "Defense_Mode": "defense_mode",
    "DinoMod": "dinomod",
    "FuturismCataclysmLegacy": "catalegacy_future",
    "Generic_Guns": "generic_guns",
    "Isolation-Protocol": "isolation_protocol",
    "Limb_WIP": "limb_wip",
    "Magiclysm": "magiclysm",
    "MindOverMatter": "mom",
    "No_Hope": "no_hope",
    "Perk_melee": "perk_melee",
    "Sky_Island": "skyisland",
    "Standard_Combat_Tests": "standard_combat_test",
    "TEST_DATA": "test_data",
    "TropiCataclysm": "tropicata",
    "XedraWood": "xedrawood",
    "Xedra_Evolved": "xedra",
    "aftershock_exoplanet": "aftershock_exoplanet",
    "classic_zombies": "classic_zombies",
    "dda": "dda",
    "desert_region": "desert_region",
    "extra_mut_scen": "extra_mut_scens",
    "hunvre": "hunvre",
    "innawood": "innawood",
    "rural_biome": "ruralbiome",
}


@dataclass(frozen=True)
class LuaToken:
    kind: str
    value: str
    line: int


def normalize_mod_prefix(runtime_mod_id: str) -> str:
    return OFFICIAL_MOD_PREFIX_MAP.get(runtime_mod_id, runtime_mod_id.lower())


def _read_mod_runtime_id(mod_dir: Path) -> str | None:
    mod_lua = mod_dir / "mod.lua"
    if mod_lua.is_file():
        text = mod_lua.read_text(encoding="utf-8", errors="replace")
        match = MOD_LUA_ID_RE.search(text)
        if match:
            return match.group(1)
    modinfo = mod_dir / "modinfo.json"
    if modinfo.is_file():
        try:
            data = json.loads(modinfo.read_text(encoding="utf-8"))
        except (OSError, json.JSONDecodeError):
            return None
        entries = data if isinstance(data, list) else [data]
        for item in entries:
            if isinstance(item, dict) and item.get("type") == "MOD_INFO":
                mod_id = item.get("id")
                if isinstance(mod_id, str) and mod_id:
                    return mod_id
    return None


def discover_mod_prefixes(root: Path) -> tuple[dict[str, str], set[str]]:
    dir_to_prefix = dict(KNOWN_MOD_DIR_PREFIXES)
    valid_prefixes = set(OFFICIAL_MOD_PREFIX_MAP.values()) | set(
        KNOWN_MOD_DIR_PREFIXES.values()
    )
    mods_root = root / "data/mods"
    if mods_root.is_dir():
        for mod_dir in mods_root.iterdir():
            if not mod_dir.is_dir():
                continue
            runtime_id = _read_mod_runtime_id(mod_dir)
            if runtime_id:
                prefix = normalize_mod_prefix(runtime_id)
            elif mod_dir.name in dir_to_prefix:
                prefix = dir_to_prefix[mod_dir.name]
            else:
                prefix = normalize_mod_prefix(mod_dir.name)
            dir_to_prefix[mod_dir.name] = prefix
            valid_prefixes.add(prefix)
    return dir_to_prefix, valid_prefixes


def _match_long_bracket(text: str, pos: int) -> int | None:
    if pos >= len(text) or text[pos] != "[":
        return None
    idx = pos + 1
    while idx < len(text) and text[idx] == "=":
        idx += 1
    if idx < len(text) and text[idx] == "[":
        return idx - pos - 1
    return None


def _scan_long_bracket_end(text: str, start: int, eq_count: int) -> int:
    closing = "]" + ("=" * eq_count) + "]"
    end = text.find(closing, start)
    return len(text) if end < 0 else end + len(closing)


def _scan_short_string_end(text: str, start: int, quote: str) -> int:
    pos = start + 1
    length = len(text)
    while pos < length:
        ch = text[pos]
        if ch == "\\":
            pos += 2
            continue
        if ch == quote:
            return pos + 1
        if ch == "\n":
            return pos
        pos += 1
    return length


def blank_lua_comments(text: str) -> list[str]:
    """Replace Lua comments with spaces while keeping line count."""
    out: list[str] = []
    pos = 0
    length = len(text)
    while pos < length:
        ch = text[pos]
        if ch in ('"', "'"):
            end = _scan_short_string_end(text, pos, ch)
            out.append(text[pos:end])
            pos = end
        elif ch == "[" and (eq := _match_long_bracket(text, pos)) is not None:
            end = _scan_long_bracket_end(text, pos + eq + 2, eq)
            out.append(text[pos:end])
            pos = end
        elif ch == "-" and pos + 1 < length and text[pos + 1] == "-":
            eq = _match_long_bracket(text, pos + 2)
            if eq is not None:
                end = _scan_long_bracket_end(text, pos + 4 + eq, eq)
            else:
                nl = text.find("\n", pos + 2)
                end = nl if nl >= 0 else length
            chunk = text[pos:end]
            out.append("".join("\n" if c == "\n" else " " for c in chunk))
            pos = end
        else:
            out.append(ch)
            pos += 1
    return "".join(out).splitlines()


def tokenize_lua(text: str) -> list[LuaToken]:
    """Tokenize Lua source skipping comments while preserving line numbers."""
    tokens: list[LuaToken] = []
    pos = 0
    line = 1
    length = len(text)
    while pos < length:
        ch = text[pos]
        if ch == "\n":
            line += 1
            pos += 1
        elif ch in (" ", "\t", "\r", "\f", "\v"):
            pos += 1
        elif ch == "-" and pos + 1 < length and text[pos + 1] == "-":
            eq = _match_long_bracket(text, pos + 2)
            if eq is not None:
                end = _scan_long_bracket_end(text, pos + 4 + eq, eq)
            else:
                nl = text.find("\n", pos + 2)
                end = nl if nl >= 0 else length
            line += text.count("\n", pos, end)
            pos = end
        elif ch in ('"', "'"):
            end = _scan_short_string_end(text, pos, ch)
            closed = end <= length and text[end - 1:end] == ch
            inner = text[pos + 1: end - 1 if closed else end]
            tokens.append(LuaToken("STRING", inner, line))
            line += text.count("\n", pos, end)
            pos = end
        elif ch == "[" and (eq := _match_long_bracket(text, pos)) is not None:
            body_start = pos + eq + 2
            end = _scan_long_bracket_end(text, body_start, eq)
            close_len = eq + 2
            body_end = (
                end - close_len if end >= body_start + close_len else end
            )
            tokens.append(LuaToken("STRING", text[body_start:body_end], line))
            line += text.count("\n", pos, end)
            pos = end
        elif ch.isalpha() or ch == "_":
            end = pos + 1
            while end < length and (text[end].isalnum() or text[end] == "_"):
                end += 1
            tokens.append(LuaToken("IDENT", text[pos:end], line))
            pos = end
        elif ch.isdigit() or (
            ch == "." and pos + 1 < length and text[pos + 1].isdigit()
        ):
            end = pos + 1
            while end < length and (
                text[end].isalnum() or text[end] in (".", "_")
            ):
                is_exp = text[end] in ("e", "E", "p", "P")
                if is_exp and end + 1 < length and text[end + 1] in ("+", "-"):
                    end += 2
                else:
                    end += 1
            tokens.append(LuaToken("NUMBER", text[pos:end], line))
            pos = end
        else:
            tokens.append(LuaToken("PUNCT", ch, line))
            pos += 1
    return tokens


def scan_balanced(
    tokens: list[LuaToken], open_idx: int, open_ch: str, close_ch: str
) -> int:
    depth = 0
    for idx in range(open_idx, len(tokens)):
        tok = tokens[idx]
        if tok.kind == "PUNCT":
            if tok.value == open_ch:
                depth += 1
            elif tok.value == close_ch:
                depth -= 1
                if depth == 0:
                    return idx
    return len(tokens) - 1


def split_top_args(tokens: list[LuaToken]) -> list[list[LuaToken]]:
    args: list[list[LuaToken]] = []
    cur: list[LuaToken] = []
    depth = 0
    for tok in tokens:
        if tok.kind == "PUNCT":
            if tok.value in ("(", "{", "["):
                depth += 1
            elif tok.value in (")", "}", "]"):
                depth = max(0, depth - 1)
            elif tok.value == "," and depth == 0:
                args.append(cur)
                cur = []
                continue
        cur.append(tok)
    if cur or args:
        args.append(cur)
    return args


def extract_table_fields(
    table_tokens: list[LuaToken],
) -> dict[str, list[LuaToken]]:
    inner = table_tokens[1:-1] if len(table_tokens) >= 2 else []
    fields: dict[str, list[LuaToken]] = {}
    items: list[list[LuaToken]] = []
    cur: list[LuaToken] = []
    depth = 0
    for tok in inner:
        if tok.kind == "PUNCT":
            if tok.value in ("(", "{", "["):
                depth += 1
            elif tok.value in (")", "}", "]"):
                depth = max(0, depth - 1)
            elif tok.value in (",", ";") and depth == 0:
                if cur:
                    items.append(cur)
                    cur = []
                continue
        cur.append(tok)
    if cur:
        items.append(cur)
    for entry in items:
        if (
            len(entry) >= 3
            and entry[0].kind == "IDENT"
            and entry[1].kind == "PUNCT"
            and entry[1].value == "="
        ):
            fields[entry[0].value] = entry[2:]
    return fields


def unwrap_string_literal(tokens: list[LuaToken]) -> str | None:
    trimmed = tokens
    while (
        len(trimmed) >= 2
        and trimmed[0].kind == "PUNCT"
        and trimmed[0].value == "("
        and trimmed[-1].kind == "PUNCT"
        and trimmed[-1].value == ")"
    ):
        trimmed = trimmed[1:-1]
    if len(trimmed) == 1 and trimmed[0].kind == "STRING":
        return trimmed[0].value
    return None


def match_require_target(tokens: list[LuaToken], idx: int) -> str | None:
    if (
        idx + 4 >= len(tokens)
        or tokens[idx].kind != "IDENT"
        or tokens[idx].value != "local"
        or tokens[idx + 1].kind != "IDENT"
        or tokens[idx + 2].kind != "PUNCT"
        or tokens[idx + 2].value != "="
        or tokens[idx + 3].kind != "IDENT"
        or tokens[idx + 3].value != "require"
    ):
        return None
    j = idx + 4
    if (
        j < len(tokens)
        and tokens[j].kind == "PUNCT"
        and tokens[j].value == "("
    ):
        j += 1
    if j < len(tokens) and tokens[j].kind == "STRING":
        return tokens[j].value
    return None


def collect_hook_aliases(tokens: list[LuaToken]) -> set[str]:
    aliases = {"hooks"}
    for i in range(len(tokens) - 4):
        if match_require_target(tokens, i) == "ccb_hooks":
            aliases.add(tokens[i + 1].value)
    return aliases
