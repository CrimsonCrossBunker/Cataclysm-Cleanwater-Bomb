"""Token-based translation extraction rules for CCB Platform v1 Lua files."""

from __future__ import annotations

import re
from typing import Any

# Pure <...> tag sequences are excluded per PR #1545 (e.g. "<u_val:x>").
_TAG_RE = re.compile(r"<[^<>]+>")
_ASCII_ALPHA_RE = re.compile(r"[A-Za-z]")
_ASCII_WORD_RE = re.compile(r"[A-Za-z]{2,}")
_ALL_CAPS_ID_RE = re.compile(r"^[A-Z0-9_.:/-]+$")
_SNAKE_ID_RE = re.compile(r"^[a-z0-9]+_[a-z0-9_]+$")

_SPELL_FIELDS = frozenset({
    "name", "description", "message", "sound_description", "npc_message",
    "caster_condition_fail_message", "target_condition_fail_message",
})
_MA_FIELDS = frozenset({"name", "description"})
_MA_BUFF_KEYS = frozenset({
    "static_buffs", "onhit_buffs", "ondodge_buffs", "onmiss_buffs",
    "onattack_buffs", "onblock_buffs", "ongethit_buffs", "onmove_buffs",
    "onpause_buffs", "oncrit_buffs", "onkill_buffs",
})
_TECH_FIELDS = frozenset({
    "name", "description", "condition_description", "message",
})
_ITEM_SINGULAR_FIELDS = frozenset({
    "description", "text", "message", "menu_text", "prompt", "verb", "gerund",
    "revert_message", "plant_name", "damage_verb", "reload_noise",
    "bolt_cycle_noise", "clip_eject_noise", "done_message", "success_message",
    "noise_message", "charges_extinguish_message", "water_extinguish_message",
    "summon_msg", "not_ready_msg", "friendly_msg", "hostile_msg",
    "damage_failure", "need_charges_message", "need_fire_message", "location",
    "label",
})
_ITEM_NESTED_KEYS = frozenset({
    "pockets", "use_action", "use_actions", "actions", "gun", "armor", "tool",
    "seed", "book", "relic_data", "tick_action", "tick_actions",
    "mod_targets", "gunmod", "pocket_data", "firing_modes", "modes",
    "snippets", "snippet_category", "inheritance", "add", "extend",
})
_MON_FIELDS = frozenset({
    "description", "message", "npc_message", "miss_msg_u", "miss_msg_npc",
    "no_dmg_msg_u", "no_dmg_msg_npc", "hit_dmg_u", "hit_dmg_npc",
    "targeting_sound", "no_ammo_sound", "casting_message", "avatar_hit",
    "npc_hit", "avatar_miss", "npc_miss", "avatar_no_damage", "npc_no_damage",
    "monster_message",
})
_MON_NESTED_KEYS = frozenset({
    "special_attacks", "attacks", "gun", "spell", "effects", "effect",
    "death_function", "outcome", "outcomes", "inheritance", "add", "extend",
})
_ADDICTION_FIELDS = frozenset({"name", "type_name", "description"})
_OTHER_DEFINE_KINDS = frozenset({
    "define_furniture", "define_terrain", "define_trap", "define_mutation",
    "define_map_extra", "define_field_type", "define_fault",
    "define_fault_fix",
    "define_construction", "define_proficiency", "define_achievement",
    "define_conduct", "define_npc", "define_npc_class", "define_mission",
    "define_item_action", "define_weakpoint_set", "define_overmap_terrain",
    "define_vehicle", "define_vehicle_part", "define_widget",
})
_OTHER_DEFINE_FIELDS = frozenset({
    "name", "description", "message", "npc_message", "player_message",
    "activation_message", "sound", "failure_sound", "failure", "pre_note",
    "lockpick_message", "success_message", "query_message", "speech",
    "redundant_message", "condition_fail_msg", "farewell", "refusal",
    "job_description", "unique_name", "suffix", "radiation_hurt_message",
    "text", "label", "access_denied", "failure_explanation",
})
_MAPGEN_KINDS = frozenset({"define_mapgen", "define_mapgen_palette"})
_LOGIC_UI_FIELDS = frozenset({
    "label", "desc", "description", "title", "fail", "fail_msg", "start_msg",
    "init_msg", "active_msg", "fade_msg", "gain_msg", "bio_label", "bio_desc",
    "mem_label", "travel_label", "choice_label", "msg", "text", "prompt",
    "notice", "msg_not_cloudy", "msg_cloudy", "spiritual_msg", "rare_msg",
    "normal_msg", "cloudy_msg", "name_debug", "id_debug",
})
_MOD_MSG_FIELDS = frozenset({
    "msg_on", "msg_off", "msg_no_mana", "msg_no_blood", "msg_maint",
    "msg_maint_fail",
})
_FACTION_FIELDS = frozenset({
    "name", "desc", "difficulty", "time", "items_label", "footer",
})
_GATE_FIELDS = frozenset({
    "pull_message", "open_message", "close_message", "fail_message",
})
_FILTERED_CALLS = (
    (["helpers", ".", "msg"], 1),
    (["core", ".", "msg"], 1),
    (["H", ".", "msg"], 1),
    (["H", ".", "tr"], 1),
    (["helpers", ".", "notice"], 1),
    (["core", ".", "notice"], 1),
    (["H", ".", "notice"], 1),
    (["helpers", ".", "expand_text"], 1),
    (["core", ".", "expand_text"], 1),
    (["H", ".", "expand_text"], 1),
    (["H", ".", "emit_sound"], 4),
    (["H", ".", "emit_sound_at"], 4),
    (["helpers", ".", "emit_sound"], 4),
    (["core", ".", "emit_sound"], 4),
    (["player_message"], 2),
    (["say"], 2),
)
_DEFINE_PREFIXES = (["ccb", ".", "content", "."], ["content", "."])


def _unquote(raw: str) -> str | None:
    if len(raw) >= 2 and raw[0] == raw[-1] and raw[0] in ("'", '"'):
        return (
            raw[1:-1].replace('\\"', '"').replace("\\'", "'")
            .replace("\\n", "\n").replace("\\t", "\t").replace("\\\\", "\\")
        )
    if raw.startswith("["):
        pos = 1
        while pos < len(raw) and raw[pos] == "=":
            pos += 1
        if pos < len(raw) and raw[pos] == "[":
            close = "]" + ("=" * (pos - 1)) + "]"
            end = raw.rfind(close)
            if end > pos:
                return raw[pos + 1: end]
    return None


def _is_translatable(
    raw: str, *, allow_snake: bool = False, min_word_len: int = 1
) -> bool:
    text = _unquote(raw)
    if text is None:
        return False
    stripped = text.strip()
    if not stripped:
        return False
    no_tags = _TAG_RE.sub("", stripped).strip()
    no_brackets = no_tags.strip("[](){}<>.,:;!? -")
    if not no_brackets or not _ASCII_ALPHA_RE.search(no_brackets):
        return False
    if min_word_len >= 2 and not _ASCII_WORD_RE.search(no_brackets):
        return False
    if " " not in stripped:
        if _ALL_CAPS_ID_RE.match(stripped) and not (
            len(stripped) <= 3 and stripped.isalpha()
        ):
            return False
        if not allow_snake and _SNAKE_ID_RE.match(stripped):
            return False
    return True


def _plural_lit(raw: str) -> str:
    if len(raw) >= 2 and raw[0] == raw[-1] and raw[0] in ("'", '"'):
        return raw[:-1] + "s" + raw[-1]
    return f'{raw} .. "s"'


def _direct_lit(tokens: list[Any], idx: int) -> Any | None:
    if idx >= len(tokens):
        return None
    tok = tokens[idx]
    if tok.kind != "string" or "\n" in tok.value or "\r" in tok.value:
        return None
    if idx + 1 < len(tokens) and tokens[idx + 1].value not in (
        ",", ";", "}", ")"
    ):
        return None
    return tok


def _text_call(raw: str, context: str | None = None) -> str:
    if context is not None:
        return f'ccb.content.text({raw}, "{context}")'
    return f"ccb.content.text({raw})"


def _quote_lua(text: str) -> str:
    esc = text.replace("\\", "\\\\").replace('"', '\\"')
    return '"' + esc.replace("\n", "\\n").replace("\t", "\\t") + '"'


def _unprefix_recipe_cat(cat_id: str) -> str | None:
    if not cat_id.startswith("CC_") or cat_id == "CC_NONCRAFT":
        return None
    return cat_id[3:] or None


def _unprefix_recipe_subcat(
    sub_id: str, cat_id: str | None = None
) -> str | None:
    if sub_id == "CSC_ALL":
        return "ALL"
    if cat_id and cat_id.startswith("CC_"):
        prefix = f"CSC_{cat_id[3:]}_"
        if sub_id.startswith(prefix):
            return sub_id[len(prefix):] or None
    parts = sub_id.split("_", 2) if sub_id.startswith("CSC_") else []
    return parts[2] if len(parts) == 3 and parts[2] else None


def _plural_call(raw: str, plural_raw: str | None = None) -> str:
    pl = plural_raw if plural_raw is not None else _plural_lit(raw)
    return f"ccb.content.plural_text({raw}, {pl})"


def _memorial_calls(raw: str) -> str:
    return " .. ".join(
        f'ccb.content.text({raw}, "memorial_{g}")' for g in ("male", "female")
    )


def _array_elems(tokens: list[Any], tbl: Any) -> list[int]:
    if tbl is None or tbl.end_token_index is None:
        return []
    out: list[int] = []
    idx, end, depth, expect = tbl.token_index + 1, tbl.end_token_index, 0, True
    while idx < end:
        tok = tokens[idx]
        if depth == 0 and expect and tok.value not in (",", ";"):
            is_kv = (
                tok.kind == "identifier" and
                idx + 1 < end and
                tokens[idx + 1].value == "="
            )
            if not is_kv:
                out.append(idx)
            expect = False
        if tok.value in ("{", "(", "["):
            depth += 1
        elif tok.value in ("}", ")", "]"):
            depth = max(0, depth - 1)
        elif depth == 0 and tok.value in (",", ";"):
            expect = True
        idx += 1
    return out


def _match_define(
    tokens: list[Any], tbl: Any, kinds: frozenset[str]
) -> str | None:
    ctor = tbl.token_index - 1
    if ctor >= 0 and tokens[ctor].value == "(":
        ctor -= 1
    if ctor < 1 or tokens[ctor].value not in kinds:
        return None
    for prefix in _DEFINE_PREFIXES:
        plen = len(prefix)
        if (
            ctor >= plen and
            [t.value for t in tokens[ctor - plen: ctor]] == prefix
        ):
            return tokens[ctor].value
    return None


def _add_field(
    edits: dict[tuple[int, int], str],
    tokens: list[Any],
    tbl: Any,
    field: str,
    *,
    plural: bool = False,
    allow_snake: bool = False,
    min_word_len: int = 1,
    memorial: bool = False,
) -> None:
    for idx in tbl.fields.get(field, []):
        tok = _direct_lit(tokens, idx)
        if tok is None or not _is_translatable(
            tok.value, allow_snake=allow_snake, min_word_len=min_word_len
        ):
            continue
        key = (tok.start, tok.end)
        if key in edits:
            continue
        if memorial:
            edits[key] = _memorial_calls(tok.value)
        elif plural:
            edits[key] = _plural_call(tok.value)
        else:
            edits[key] = _text_call(tok.value)


def _add_array(
    edits: dict[tuple[int, int], str],
    tokens: list[Any],
    tables: dict[int, Any],
    owner: Any,
    field: str,
) -> None:
    for idx in owner.fields.get(field, []):
        arr = tables.get(idx)
        if arr is None:
            continue
        for elem_idx in _array_elems(tokens, arr):
            tok = _direct_lit(tokens, elem_idx)
            if tok is not None and _is_translatable(tok.value):
                edits.setdefault((tok.start, tok.end), _text_call(tok.value))


def _walk_nested(
    tokens: list[Any],
    tables: dict[int, Any],
    owner: Any,
    keys: frozenset[str],
    visitor: Any,
) -> None:
    for key in keys:
        for idx in owner.fields.get(key, []):
            sub = tables.get(idx)
            if sub is None:
                continue
            if sub.fields:
                visitor(sub)
            for elem_idx in _array_elems(tokens, sub):
                elem_tbl = tables.get(elem_idx)
                if elem_tbl is not None:
                    visitor(elem_tbl)


def _collect_item(
    edits: dict[tuple[int, int], str],
    tokens: list[Any],
    tables: dict[int, Any],
    tbl: Any,
    *,
    is_top: bool = False,
) -> None:
    if is_top:
        _add_field(edits, tokens, tbl, "name", plural=True)
    for field in _ITEM_SINGULAR_FIELDS:
        _add_field(edits, tokens, tbl, field)
    _add_array(edits, tokens, tables, tbl, "messages")
    for key in ("variants", "conditional_names"):
        for idx in tbl.fields.get(key, []):
            arr = tables.get(idx)
            if arr is None:
                continue
            for elem_idx in _array_elems(tokens, arr):
                v = tables.get(elem_idx)
                if v is not None:
                    _add_field(edits, tokens, v, "name", plural=True)
                    _collect_item(edits, tokens, tables, v, is_top=False)
    for key in ("pockets", "pocket_data"):
        for idx in tbl.fields.get(key, []):
            arr = tables.get(idx)
            if arr is None:
                continue
            for elem_idx in _array_elems(tokens, arr):
                p = tables.get(elem_idx)
                if p is not None:
                    _add_field(edits, tokens, p, "name")
    _walk_nested(
        tokens, tables, tbl, _ITEM_NESTED_KEYS,
        lambda sub: _collect_item(edits, tokens, tables, sub, is_top=False),
    )


def _collect_monster(
    edits: dict[tuple[int, int], str],
    tokens: list[Any],
    tables: dict[int, Any],
    tbl: Any,
    *,
    is_top: bool = False,
) -> None:
    if is_top:
        _add_field(edits, tokens, tbl, "name", plural=True)
    for field in _MON_FIELDS:
        _add_field(edits, tokens, tbl, field)
    _walk_nested(
        tokens, tables, tbl, _MON_NESTED_KEYS,
        lambda sub: _collect_monster(edits, tokens, tables, sub, is_top=False),
    )


def _collect_mapgen(
    edits: dict[tuple[int, int], str],
    tokens: list[Any],
    tables: dict[int, Any],
    tbl: Any,
) -> None:
    def visit_comp(comp: Any) -> None:
        _add_field(edits, tokens, comp, "name")
        _add_field(edits, tokens, comp, "access_denied")
        _walk_nested(
            tokens, tables, comp, frozenset({"options"}),
            lambda opt: _add_field(edits, tokens, opt, "label"),
        )

    def collect_scope(scope: Any) -> None:
        def visit_glyph_map(keys: tuple[str, ...], visitor: Any) -> None:
            for key in keys:
                for idx in scope.fields.get(key, []):
                    gmap = tables.get(idx)
                    if gmap is None or gmap.end_token_index is None:
                        continue
                    depth = 0
                    j = gmap.token_index + 1
                    while j < gmap.end_token_index:
                        val = tokens[j].value
                        if val == "{" and depth == 0 and j in tables:
                            child = tables[j]
                            visitor(child)
                            if child.end_token_index is not None:
                                j = child.end_token_index + 1
                                continue
                        if val in ("{", "(", "["):
                            depth += 1
                        elif val in ("}", ")", "]") and depth > 0:
                            depth -= 1
                        j += 1

        _walk_nested(
            tokens, tables, scope,
            frozenset({
                "computer", "computers", "place_computers",
                "computer_placements",
            }),
            visit_comp,
        )
        visit_glyph_map(("computer_glyphs",), visit_comp)
        _walk_nested(
            tokens, tables, scope,
            frozenset({
                "sign", "signs", "signage", "place_signs", "sign_placements",
                "graffiti", "place_graffiti", "graffiti_placements",
            }),
            lambda sign: _add_field(edits, tokens, sign, "text"),
        )
        visit_glyph_map(
            ("sign_glyphs", "graffiti_glyphs"),
            lambda sign: _add_field(edits, tokens, sign, "text"),
        )

    collect_scope(tbl)
    for container in ("object", "layout"):
        for obj_idx in tbl.fields.get(container, []):
            obj = tables.get(obj_idx)
            if obj is not None:
                collect_scope(obj)


def _collect_call_args(
    edits: dict[tuple[int, int], str],
    tokens: list[Any],
    tables: dict[int, Any],
    norm_path: str,
) -> None:
    rules = list(_FILTERED_CALLS)
    if norm_path.endswith("/mutations.lua"):
        arg_nums = (5, 6) if "/Magiclysm/" in norm_path else (4, 5)
        for num in arg_nums:
            rules.append((["cast_spell_mutation"], num))
    by_last: dict[str, list[tuple[list[str], int]]] = {}
    for seq, arg_idx in rules:
        by_last.setdefault(seq[-1], []).append((seq, arg_idx))
    for i, tok in enumerate(tokens):
        if tok.kind != "identifier":
            continue
        if i + 1 >= len(tokens) or tokens[i + 1].value != "(":
            continue
        if tok.value == "set_translated_string":
            depth, j = 0, i + 2
            while j < len(tokens):
                t = tokens[j]
                if t.value in ("{", "(", "["):
                    depth += 1
                elif t.value in ("}", ")", "]"):
                    if depth == 0:
                        break
                    depth -= 1
                elif depth == 0 and t.value == ",":
                    arr = tables.get(j + 1)
                    if arr is not None:
                        for elem_idx in _array_elems(tokens, arr):
                            lit = _direct_lit(tokens, elem_idx)
                            if lit is not None and _is_translatable(lit.value):
                                edits.setdefault(
                                    (lit.start, lit.end), _text_call(lit.value)
                                )
                    break
                j += 1
            continue
        if tok.value not in by_last:
            continue
        for seq, target_arg in by_last[tok.value]:
            start = i - len(seq) + 1
            if start < 0 or [t.value for t in tokens[start: i + 1]] != seq:
                continue
            arg_num, arg_start, depth, j = 1, i + 2, 0, i + 2
            while j < len(tokens):
                t = tokens[j]
                if t.value in ("{", "(", "["):
                    depth += 1
                elif t.value in ("}", ")", "]"):
                    if depth == 0:
                        if arg_num == target_arg and arg_start < j:
                            lit = _direct_lit(tokens, arg_start)
                            if lit is not None and _is_translatable(lit.value):
                                edits.setdefault(
                                    (lit.start, lit.end), _text_call(lit.value)
                                )
                        break
                    depth -= 1
                elif depth == 0 and t.value == ",":
                    if arg_num == target_arg and arg_start < j:
                        lit = _direct_lit(tokens, arg_start)
                        if lit is not None and _is_translatable(lit.value):
                            edits.setdefault(
                                (lit.start, lit.end), _text_call(lit.value)
                            )
                    arg_num += 1
                    arg_start = j + 1
                j += 1


def _collect_static_defines(
    edits: dict[tuple[int, int], str],
    tokens: list[Any],
    tables: dict[int, Any],
) -> None:
    kinds = _OTHER_DEFINE_KINDS | _MAPGEN_KINDS | frozenset({
        "define_spell", "define_martial_art", "define_technique",
        "define_item", "define_monster", "define_addiction_type",
        "define_pet_slot", "define_magic_type", "define_overmap_special",
        "define_fixed_overmap_special",
    })
    for tbl in tables.values():
        kind = _match_define(tokens, tbl, kinds)
        if kind is None:
            continue
        if kind == "define_spell":
            for f in _SPELL_FIELDS:
                _add_field(edits, tokens, tbl, f)
            _walk_nested(
                tokens, tables, tbl, frozenset({"extra_spells"}),
                lambda s: (
                    _add_field(edits, tokens, s, "message"),
                    _add_field(edits, tokens, s, "npc_message"),
                ),
            )
        elif kind == "define_martial_art":
            for f in _MA_FIELDS:
                _add_field(edits, tokens, tbl, f)
            _add_array(edits, tokens, tables, tbl, "initiate")
            _walk_nested(
                tokens, tables, tbl, _MA_BUFF_KEYS,
                lambda s: (
                    _add_field(edits, tokens, s, "name"),
                    _add_field(edits, tokens, s, "description"),
                ),
            )
        elif kind == "define_technique":
            for f in _TECH_FIELDS:
                _add_field(edits, tokens, tbl, f)
            _add_array(edits, tokens, tables, tbl, "messages")
            _walk_nested(
                tokens, tables, tbl, frozenset({"effects"}),
                lambda s: _add_field(edits, tokens, s, "message"),
            )
        elif kind == "define_item":
            _collect_item(edits, tokens, tables, tbl, is_top=True)
        elif kind == "define_monster":
            _collect_monster(edits, tokens, tables, tbl, is_top=True)
        elif kind == "define_addiction_type":
            for f in _ADDICTION_FIELDS:
                _add_field(
                    edits, tokens, tbl, f, allow_snake=(f == "type_name")
                )
        elif kind == "define_pet_slot":
            for f in ("name", "description"):
                _add_field(edits, tokens, tbl, f)
        elif kind == "define_magic_type":
            _add_field(edits, tokens, tbl, "cannot_cast_message")
        elif kind in _MAPGEN_KINDS:
            _collect_mapgen(edits, tokens, tables, tbl)
        elif kind in (
            "define_overmap_special", "define_fixed_overmap_special"
        ):
            _walk_nested(
                tokens, tables, tbl, frozenset({"overmaps", "tiles"}),
                lambda elem: _add_field(edits, tokens, elem, "camp_name"),
            )
        elif kind in _OTHER_DEFINE_KINDS:
            min_wl = 2 if kind == "define_widget" else 1
            for f in _OTHER_DEFINE_FIELDS:
                _add_field(edits, tokens, tbl, f, min_word_len=min_wl)


_SIMPLE_PATH_FIELD_RULES = (
    (("/faction_missions.lua",), "id", tuple(_FACTION_FIELDS)),
    (("/overmap_land_use_codes.lua",), "code", ("name", "description")),
    (("/gates.lua",), None, tuple(_GATE_FIELDS)),
    (("/vehicle_part_locations.lua",), "z_order", ("name", "description")),
    (("/limb_scores.lua",), "affected_by_wounds", ("name",)),
    (("/clothing_mods.lua",), None, ("apply_prompt", "remove_prompt")),
    (("/core_json_flags.lua",), "id", ("name", "info")),
    (("/pooka_shapeshifting.lua", "/vampire_abilities.lua"), None,
     tuple(_MOD_MSG_FIELDS)),
)


def _single_lit(tokens: list[Any], tbl: Any, key: str) -> Any | None:
    idxs = tbl.fields.get(key, [])
    return _direct_lit(tokens, idxs[0]) if len(idxs) == 1 else None


def _collect_native_paths(
    edits: dict[tuple[int, int], str],
    tokens: list[Any],
    tables: dict[int, Any],
    norm_path: str,
) -> None:
    if "/native_effects/" in norm_path or "/effects/" in norm_path or (
        norm_path.endswith("/effects.lua")
    ):
        for tbl in tables.values():
            for f in ("apply_memorial_log", "remove_memorial_log"):
                _add_field(edits, tokens, tbl, f, memorial=True)
    if norm_path.endswith("/mutation_categories.lua"):
        for tbl in tables.values():
            _add_field(edits, tokens, tbl, "memorial_message", memorial=True)
    for suffixes, guard, fields in _SIMPLE_PATH_FIELD_RULES:
        if norm_path.endswith(suffixes):
            for tbl in tables.values():
                if guard is None or guard in tbl.fields:
                    for f in fields:
                        _add_field(edits, tokens, tbl, f)
    if norm_path.endswith("/dreams.lua"):
        for tbl in tables.values():
            _add_array(edits, tokens, tables, tbl, "messages")
            elems = _array_elems(tokens, tbl)
            k = _direct_lit(tokens, elems[0]) if len(elems) == 2 else None
            v = _direct_lit(tokens, elems[1]) if len(elems) == 2 else None
            if k and _unquote(k.value) == "message" and v and _is_translatable(
                v.value
            ):
                edits.setdefault((v.start, v.end), _text_call(v.value))
    if "/statistics/" in norm_path or norm_path.endswith("/statistics.lua"):
        for tbl in tables.values():
            d_tok = _single_lit(tokens, tbl, "description")
            if d_tok is None or not _is_translatable(d_tok.value):
                continue
            p_tok = _single_lit(tokens, tbl, "description_plural")
            repl = (
                _plural_call(d_tok.value, p_tok.value)
                if p_tok is not None and _is_translatable(p_tok.value)
                else _text_call(d_tok.value)
            )
            edits.setdefault((d_tok.start, d_tok.end), repl)
    if norm_path.endswith("/world_option_sliders.lua"):
        for tbl in tables.values():
            if "default_level" in tbl.fields or "level" in tbl.fields:
                for f in ("name", "description"):
                    _add_field(edits, tokens, tbl, f)
    if norm_path.endswith("/end_screens.lua"):
        for tbl in tables.values():
            _add_field(edits, tokens, tbl, "last_words_label")
            elems = _array_elems(tokens, tbl)
            tag = _direct_lit(tokens, elems[0]) if len(elems) == 4 else None
            msg = _direct_lit(tokens, elems[3]) if len(elems) == 4 else None
            if tag and _unquote(tag.value) == "info" and msg and (
                _is_translatable(msg.value)
            ):
                edits.setdefault((msg.start, msg.end), _text_call(msg.value))
    if norm_path.endswith("/speed_descriptions.lua"):
        for tbl in tables.values():
            elems = _array_elems(tokens, tbl)
            if len(elems) == 2 and elems[1] in tables:
                for s_idx in _array_elems(tokens, tables[elems[1]]):
                    tok = _direct_lit(tokens, s_idx)
                    if tok is not None and _is_translatable(tok.value):
                        edits.setdefault(
                            (tok.start, tok.end), _text_call(tok.value)
                        )
    if norm_path.endswith("/addictions.lua"):
        for tbl in tables.values():
            if "craving_morale" in tbl.fields or "sated_turns" in tbl.fields:
                for f in _ADDICTION_FIELDS:
                    _add_field(
                        edits, tokens, tbl, f, allow_snake=(f == "type_name")
                    )
    if norm_path.endswith("/overmap_visions.lua"):
        for tbl in tables.values():
            elems = _array_elems(tokens, tbl)
            tag = _direct_lit(tokens, elems[0]) if len(elems) == 2 else None
            if (
                tag and _unquote(tag.value) == "appearance" and
                elems[1] in tables
            ):
                _add_field(edits, tokens, tables[elems[1]], "name")
    if norm_path.endswith("/dialogue/handlers.lua"):
        for tbl in tables.values():
            _add_field(edits, tokens, tbl, "msg", min_word_len=2)


def _emit_subcat_tok(
    edits: dict[tuple[int, int], str], tok: Any | None, cat_id: str | None
) -> None:
    raw = _unquote(tok.value) if tok is not None else None
    label = _unprefix_recipe_subcat(raw, cat_id) if raw is not None else None
    if tok is not None and label is not None:
        edits.setdefault((tok.start, tok.end), _text_call(_quote_lua(label)))


def _collect_recipe_categories(
    edits: dict[tuple[int, int], str],
    tokens: list[Any],
    tables: dict[int, Any],
    norm_path: str,
) -> None:
    is_cat_file = norm_path.endswith("/recipe_categories.lua")
    cat_kinds = frozenset({"define_recipe_category", "RecipeCategory"})
    for tbl in tables.values():
        if _match_define(tokens, tbl, cat_kinds) is None and not is_cat_file:
            continue
        id_tok = _single_lit(tokens, tbl, "id")
        cat_id = _unquote(id_tok.value) if id_tok is not None else None
        cat_label = _unprefix_recipe_cat(cat_id) if cat_id else None
        if id_tok is not None and cat_label is not None:
            edits.setdefault(
                (id_tok.start, id_tok.end), _text_call(_quote_lua(cat_label))
            )
        for arr_field in ("subcategories", "extend_subcategories"):
            for arr_idx in tbl.fields.get(arr_field, []):
                for elem_idx in _array_elems(tokens, tables.get(arr_idx)):
                    _emit_subcat_tok(
                        edits, _direct_lit(tokens, elem_idx), cat_id
                    )
        for calls_idx in tbl.fields.get("calls", []):
            for call_idx in _array_elems(tokens, tables.get(calls_idx)):
                elems = _array_elems(tokens, tables.get(call_idx))
                m_tok = (
                    _direct_lit(tokens, elems[0]) if len(elems) >= 2 else None
                )
                if m_tok and _unquote(m_tok.value) == "subcategory":
                    _emit_subcat_tok(
                        edits, _direct_lit(tokens, elems[1]), cat_id
                    )
    for i, tok in enumerate(tokens):
        if (
            tok.kind == "identifier" and tok.value == "subcategory" and
            i >= 1 and tokens[i - 1].value == ":" and
            i + 2 < len(tokens) and tokens[i + 1].value == "("
        ):
            _emit_subcat_tok(edits, _direct_lit(tokens, i + 2), None)


def _collect_named_colors(
    edits: dict[tuple[int, int], str],
    tokens: list[Any],
    tables: dict[int, Any],
    norm_path: str,
) -> None:
    color_kinds = frozenset({"NamedColor", "define_named_color"})
    for tbl in tables.values():
        if _match_define(tokens, tbl, color_kinds) is not None:
            for idx in tbl.fields.get("name", []):
                tok = _direct_lit(tokens, idx)
                if tok is not None and _is_translatable(tok.value):
                    repl = _text_call(tok.value, "named_color")
                    edits.setdefault((tok.start, tok.end), repl)
    if norm_path.endswith("/named_colors.lua"):
        for tbl in tables.values():
            elems = _array_elems(tokens, tbl)
            tok = (
                _direct_lit(tokens, elems[0])
                if len(elems) in (4, 5) else None
            )
            if tok is not None and _is_translatable(tok.value):
                repl = _text_call(tok.value, "named_color")
                edits.setdefault((tok.start, tok.end), repl)


def collect_rule_edits(
    tokens: list[Any], tables: dict[int, Any], source_path: str = ""
) -> list[tuple[int, int, str]]:
    """Return non-overlapping (start, end, replacement) rewrite edits."""
    norm_path = source_path.replace("\\", "/")
    if norm_path and not norm_path.startswith("/"):
        norm_path = "/" + norm_path
    edits: dict[tuple[int, int], str] = {}
    _collect_static_defines(edits, tokens, tables)
    _collect_recipe_categories(edits, tokens, tables, norm_path)
    _collect_named_colors(edits, tokens, tables, norm_path)
    _collect_call_args(edits, tokens, tables, norm_path)
    _collect_native_paths(edits, tokens, tables, norm_path)
    if "/logic/" in norm_path:
        for tbl in tables.values():
            for f in _LOGIC_UI_FIELDS:
                _add_field(edits, tokens, tbl, f, min_word_len=2)
    return [(s, e, repl) for (s, e), repl in edits.items()]
