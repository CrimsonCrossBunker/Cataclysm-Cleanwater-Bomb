"""Load declarative Lua Platform v1 item, migration, and blacklist records.

Used by ``generic_guns_validator.py`` so CI and local checks validate core
items and Generic Guns content stored in ``.data.lua`` / ``.lua`` modules
alongside any legacy ``.json`` files.
"""

from fnmatch import fnmatch
import os


SLOT_SUBTYPES = (
    ("tool", "TOOL"),
    ("armor", "ARMOR"),
    ("pet_armor", "PET_ARMOR"),
    ("pet_equipment", "PET_EQUIPMENT"),
    ("engine", "ENGINE"),
    ("brewing", "BREWABLE"),
    ("composting", "COMPOSTABLE"),
    ("seed", "SEED"),
    ("milling", "MILLING"),
    ("comestible", "COMESTIBLE"),
    ("bionic", "BIONIC_ITEM"),
    ("wheel", "WHEEL"),
    ("ammunition", "AMMO"),
    ("magazine", "MAGAZINE"),
    ("gun", "GUN"),
    ("gunmod", "GUNMOD"),
    ("toolmod", "TOOLMOD"),
    ("artifact", "ARTIFACT"),
)


class _TextValue:
    def __init__(self, singular):
        self.singular = singular


class _LuaTokenizer:
    def __init__(self, src, filename="<lua>"):
        self.src = src
        self.filename = filename
        self.length = len(src)
        self.pos = 0

    def _match_long_bracket(self, idx):
        if idx >= self.length or self.src[idx] != "[":
            return -1
        cur = idx + 1
        eq_count = 0
        while cur < self.length and self.src[cur] == "=":
            eq_count += 1
            cur += 1
        if cur < self.length and self.src[cur] == "[":
            return eq_count
        return -1

    def _consume_long_bracket(self, eq_count):
        # Caller positioned self.pos at opening '['
        self.pos += 2 + eq_count
        if self.pos < self.length and self.src[self.pos] == "\n":
            self.pos += 1
        closing = "]" + ("=" * eq_count) + "]"
        end_idx = self.src.find(closing, self.pos)
        if end_idx < 0:
            raise ValueError(
                "Unterminated long bracket in {}".format(self.filename))
        content = self.src[self.pos:end_idx]
        self.pos = end_idx + len(closing)
        return content

    def _skip_ws_and_comments(self):
        while self.pos < self.length:
            ch = self.src[self.pos]
            if ch.isspace():
                self.pos += 1
                continue
            if ch == "-" and self.pos + 1 < self.length and (
                    self.src[self.pos + 1] == "-"):
                self.pos += 2
                eq_count = self._match_long_bracket(self.pos)
                if eq_count >= 0:
                    self._consume_long_bracket(eq_count)
                else:
                    nl = self.src.find("\n", self.pos)
                    self.pos = self.length if nl < 0 else nl + 1
                continue
            break

    def _read_short_string(self, quote):
        self.pos += 1
        out = []
        escapes = {
            "a": "\a", "b": "\b", "f": "\f", "n": "\n",
            "r": "\r", "t": "\t", "v": "\v", "\\": "\\",
            '"': '"', "'": "'", "\n": "\n",
        }
        while self.pos < self.length:
            ch = self.src[self.pos]
            self.pos += 1
            if ch == quote:
                return "".join(out)
            if ch == "\\":
                if self.pos >= self.length:
                    break
                esc = self.src[self.pos]
                self.pos += 1
                if esc in escapes:
                    out.append(escapes[esc])
                elif esc == "z":
                    while (self.pos < self.length and
                           self.src[self.pos].isspace()):
                        self.pos += 1
                elif esc == "x":
                    out.append(chr(int(self.src[self.pos:self.pos + 2], 16)))
                    self.pos += 2
                elif esc == "u" and self.src[self.pos:self.pos + 1] == "{":
                    end_brace = self.src.find("}", self.pos + 1)
                    code = int(self.src[self.pos + 1:end_brace], 16)
                    out.append(chr(code))
                    self.pos = end_brace + 1
                elif esc.isdigit():
                    digits = esc
                    for _ in range(2):
                        if (self.pos < self.length and
                                self.src[self.pos].isdigit()):
                            digits += self.src[self.pos]
                            self.pos += 1
                        else:
                            break
                    out.append(chr(int(digits, 10)))
                else:
                    out.append(esc)
            else:
                out.append(ch)
        raise ValueError("Unterminated string in {}".format(self.filename))

    def tokens(self):
        out = []
        while True:
            self._skip_ws_and_comments()
            if self.pos >= self.length:
                break
            ch = self.src[self.pos]
            if ch in ('"', "'"):
                out.append(("STR", self._read_short_string(ch)))
                continue
            if ch == "[":
                eq_count = self._match_long_bracket(self.pos)
                if eq_count >= 0:
                    out.append(("STR", self._consume_long_bracket(eq_count)))
                    continue
            if ch.isalpha() or ch == "_":
                start = self.pos
                while (self.pos < self.length and (
                        self.src[self.pos].isalnum() or
                        self.src[self.pos] == "_")):
                    self.pos += 1
                word = self.src[start:self.pos]
                if word == "true":
                    out.append(("BOOL", True))
                elif word == "false":
                    out.append(("BOOL", False))
                elif word == "nil":
                    out.append(("NIL", None))
                else:
                    out.append(("IDENT", word))
                continue
            if ch.isdigit() or (
                    ch == "-" and self.pos + 1 < self.length and
                    self.src[self.pos + 1].isdigit()):
                start = self.pos
                if ch == "-":
                    self.pos += 1
                if self.src[self.pos:self.pos + 2].lower() == "0x":
                    self.pos += 2
                    while (self.pos < self.length and
                           self.src[self.pos] in "0123456789abcdefABCDEF"):
                        self.pos += 1
                    out.append(("NUM", int(self.src[start:self.pos], 16)))
                else:
                    is_float = False
                    while (self.pos < self.length and
                           self.src[self.pos].isdigit()):
                        self.pos += 1
                    if (self.pos < self.length and
                            self.src[self.pos] == "." and
                            self.src[self.pos:self.pos + 2] != ".."):
                        is_float = True
                        self.pos += 1
                        while (self.pos < self.length and
                               self.src[self.pos].isdigit()):
                            self.pos += 1
                    if (self.pos < self.length and
                            self.src[self.pos] in ("e", "E")):
                        is_float = True
                        self.pos += 1
                        if (self.pos < self.length and
                                self.src[self.pos] in ("+", "-")):
                            self.pos += 1
                        while (self.pos < self.length and
                               self.src[self.pos].isdigit()):
                            self.pos += 1
                    raw = self.src[start:self.pos]
                    out.append(("NUM", float(raw) if is_float else int(raw)))
                continue
            two = self.src[self.pos:self.pos + 2]
            if two in ("..", "==", "~=", "<=", ">="):
                out.append(("SYM", two))
                self.pos += 2
                continue
            out.append(("SYM", ch))
            self.pos += 1
        out.append(("EOF", None))
        return out


class _LuaParser:
    def __init__(self, tokens, filename="<lua>"):
        self.tokens = tokens
        self.filename = filename
        self.idx = 0

    def peek(self, offset=0):
        pos = self.idx + offset
        if pos >= len(self.tokens):
            return ("EOF", None)
        return self.tokens[pos]

    def next_tok(self):
        tok = self.peek()
        self.idx += 1
        return tok

    def expect_sym(self, sym):
        kind, val = self.next_tok()
        if kind != "SYM" or val != sym:
            raise ValueError("Expected {!r} in {}, got {!r}".format(
                sym, self.filename, (kind, val)))

    def parse_table(self):
        self.expect_sym("{")
        seq = []
        mapping = {}
        while True:
            kind, val = self.peek()
            if kind == "SYM" and val == "}":
                self.next_tok()
                break
            if kind == "EOF":
                raise ValueError("Unterminated table in {}".format(
                    self.filename))
            if kind == "SYM" and val == "[":
                self.next_tok()
                key = self.parse_expr()
                self.expect_sym("]")
                self.expect_sym("=")
                mapping[key] = self.parse_expr()
            elif (kind == "IDENT" and self.peek(1) == ("SYM", "=")):
                key = self.next_tok()[1]
                self.next_tok()
                mapping[key] = self.parse_expr()
            else:
                seq.append(self.parse_expr())
            if self.peek() in (("SYM", ","), ("SYM", ";")):
                self.next_tok()
        if mapping and seq:
            for i, item in enumerate(seq, 1):
                mapping[i] = item
            return mapping
        if mapping:
            return mapping
        return seq

    def parse_call_args(self):
        kind, val = self.peek()
        if kind == "SYM" and val == "{":
            return [self.parse_table()]
        if kind == "STR":
            return [self.next_tok()[1]]
        self.expect_sym("(")
        args = []
        while self.peek() != ("SYM", ")"):
            if self.peek()[0] == "EOF":
                raise ValueError("Unterminated call in {}".format(
                    self.filename))
            args.append(self.parse_expr())
            if self.peek() == ("SYM", ","):
                self.next_tok()
        self.expect_sym(")")
        return args

    def parse_primary(self):
        kind, val = self.peek()
        if kind in ("STR", "NUM", "BOOL", "NIL"):
            self.next_tok()
            return val
        if kind == "SYM" and val == "{":
            return self.parse_table()
        if kind == "SYM" and val == "(":
            self.next_tok()
            expr = self.parse_expr()
            self.expect_sym(")")
            return expr
        if kind == "SYM" and val == "-":
            self.next_tok()
            rhs = self.parse_primary()
            return -rhs if isinstance(rhs, (int, float)) else 0
        if kind == "IDENT":
            parts = [self.next_tok()[1]]
            while self.peek() in (("SYM", "."), ("SYM", ":")):
                sep = self.next_tok()[1]
                if self.peek()[0] != "IDENT":
                    break
                parts.append(sep + self.next_tok()[1])
            name = "".join(parts)
            while self.peek() in (("SYM", "("), ("SYM", "{")) or (
                    self.peek()[0] == "STR"):
                args = self.parse_call_args()
                if (name.endswith(".text") or
                        name.endswith(".plural_text") or
                        name.endswith(".text_without_extraction") or
                        name.endswith(".contextual_text") or
                        name.endswith(".contextual_plural_text")):
                    if name.endswith("contextual_text") and len(args) >= 2:
                        return _TextValue(args[1])
                    if (name.endswith("contextual_plural_text") and
                            len(args) >= 2):
                        return _TextValue(args[1])
                    return _TextValue(args[0] if args else "")
                return ("CALL", name, args)
            return ("REF", name)
        self.next_tok()
        return None

    def parse_expr(self):
        lhs = self.parse_primary()
        while self.peek() == ("SYM", ".."):
            self.next_tok()
            rhs = self.parse_primary()
            if isinstance(lhs, str) and isinstance(rhs, str):
                lhs = lhs + rhs
        return lhs


def _unwrap_text(val):
    if isinstance(val, _TextValue):
        return val.singular
    return val


def _convert_define_item(tbl):
    if not isinstance(tbl, dict) or "id" not in tbl:
        return None
    record = {"type": "ITEM"}
    if tbl.get("abstract") is True:
        record["abstract"] = tbl["id"]
    else:
        record["id"] = tbl["id"]
    if isinstance(tbl.get("copy_from"), str):
        record["copy-from"] = tbl["copy_from"]
    if isinstance(tbl.get("flags"), list):
        record["flags"] = list(tbl["flags"])
    subtypes = [
        native_id for field, native_id in SLOT_SUBTYPES if field in tbl
    ]
    if subtypes:
        record["subtypes"] = subtypes
    pockets = tbl.get("pockets")
    if isinstance(pockets, list):
        pocket_data = []
        for pocket in pockets:
            if not isinstance(pocket, dict):
                continue
            p_out = {}
            if isinstance(pocket.get("kind"), str):
                p_out["pocket_type"] = pocket["kind"]
            ammo_map = pocket.get("ammunition")
            if isinstance(ammo_map, dict):
                p_out["ammo_restriction"] = dict(ammo_map)
            pocket_data.append(p_out)
        record["pocket_data"] = pocket_data
    gun = tbl.get("gun")
    if isinstance(gun, dict):
        skill = _unwrap_text(gun.get("skill"))
        if isinstance(skill, str):
            record["skill"] = skill
    ammo = tbl.get("ammunition")
    if isinstance(ammo, dict):
        if isinstance(ammo.get("type"), str):
            record["ammo_type"] = ammo["type"]
        dmg = ammo.get("damage")
        if isinstance(dmg, dict) and isinstance(dmg.get("type"), str):
            record["damage"] = {"damage_type": dmg["type"]}
    inheritance = tbl.get("inheritance")
    if isinstance(inheritance, dict):
        offset = inheritance.get("offset")
        if isinstance(offset, dict) and "damage" not in record:
            dmg = offset.get("damage")
            if isinstance(dmg, dict) and isinstance(dmg.get("type"), str):
                record["damage"] = {"damage_type": dmg["type"]}
    return record


def parse_lua_content_file(path):
    """Extract ITEM, MIGRATION, and ITEM_BLACKLIST dicts from a Lua file."""
    with open(path, "r", encoding="utf-8") as handle:
        src = handle.read()
    if ("define_item" not in src and "ItemMigration" not in src and
            "Blacklist" not in src):
        return []
    tokens = _LuaTokenizer(src, path).tokens()
    parser = _LuaParser(tokens, path)
    records = []
    blacklists = {}
    while parser.peek()[0] != "EOF":
        kind, val = parser.peek()
        # Track: local <var> = content.Blacklist { kind = "item" }
        if (kind == "IDENT" and val == "local" and
                parser.peek(1)[0] == "IDENT" and
                parser.peek(2) == ("SYM", "=")):
            parser.next_tok()
            var_name = parser.next_tok()[1]
            parser.next_tok()
            expr = parser.parse_expr()
            if (isinstance(expr, tuple) and expr[0] == "CALL" and
                    expr[1].endswith("Blacklist") and expr[2] and
                    isinstance(expr[2][0], dict) and
                    expr[2][0].get("kind") == "item"):
                items = list(expr[2][0].get("items", []))
                blacklists[var_name] = items
            continue
        # Track: for _, <v> in ipairs { ... } do <bvar>:entry(<v>)
        if kind == "IDENT" and val == "for":
            parser.next_tok()
            loop_vars = []
            while parser.peek()[0] == "IDENT" and parser.peek()[1] != "in":
                loop_vars.append(parser.next_tok()[1])
                if parser.peek() == ("SYM", ","):
                    parser.next_tok()
            if parser.peek() == ("IDENT", "in"):
                parser.next_tok()
                iter_expr = parser.parse_expr()
                iter_list = None
                if (isinstance(iter_expr, tuple) and iter_expr[0] == "CALL" and
                        iter_expr[1] == "ipairs" and iter_expr[2] and
                        isinstance(iter_expr[2][0], list)):
                    iter_list = iter_expr[2][0]
                if parser.peek() == ("IDENT", "do"):
                    parser.next_tok()
                    val_var = loop_vars[-1] if loop_vars else None
                    while parser.peek()[0] != "EOF" and (
                            parser.peek() != ("IDENT", "end")):
                        stmt = parser.parse_expr()
                        if (iter_list is not None and
                                isinstance(stmt, tuple) and
                                stmt[0] == "CALL" and ":entry" in stmt[1]):
                            bvar = stmt[1].split(":entry", 1)[0]
                            arg = stmt[2][0] if stmt[2] else None
                            if bvar in blacklists:
                                if arg == ("REF", val_var):
                                    blacklists[bvar].extend(
                                        x for x in iter_list
                                        if isinstance(x, str))
                                elif isinstance(arg, str):
                                    blacklists[bvar].append(arg)
                    if parser.peek() == ("IDENT", "end"):
                        parser.next_tok()
                continue
        if kind == "IDENT" and val in ("do", "end", "then", "else"):
            parser.next_tok()
            continue
        expr = parser.parse_expr()
        if isinstance(expr, tuple) and expr[0] == "CALL":
            callee, args = expr[1], expr[2]
            if (callee.endswith(".define_item") or callee == "define_item"):
                if args and isinstance(args[0], dict):
                    rec = _convert_define_item(args[0])
                    if rec is not None:
                        records.append(rec)
            elif callee.endswith("ItemMigration"):
                if args and isinstance(args[0], dict) and "from" in args[0]:
                    records.append({
                        "type": "MIGRATION",
                        "id": args[0]["from"],
                        "replace": args[0].get("to", ""),
                    })
            elif ":entry" in callee:
                bvar = callee.split(":entry", 1)[0]
                if bvar in blacklists and args and isinstance(args[0], str):
                    blacklists[bvar].append(args[0])
            elif callee.endswith(".add") or callee == "add":
                if not args:
                    continue
                inner = args[0]
                if (isinstance(inner, tuple) and inner[0] == "CALL" and
                        inner[1].endswith("ItemMigration") and inner[2] and
                        isinstance(inner[2][0], dict) and
                        "from" in inner[2][0]):
                    records.append({
                        "type": "MIGRATION",
                        "id": inner[2][0]["from"],
                        "replace": inner[2][0].get("to", ""),
                    })
                elif (isinstance(inner, tuple) and inner[0] == "REF" and
                      inner[1] in blacklists):
                    records.append({
                        "type": "ITEM_BLACKLIST",
                        "items": list(blacklists[inner[1]]),
                    })
    return records


def import_lua_data(root_dir, lua_fnmatch="*.lua"):
    """Walk ``root_dir`` and load declarative Lua content records."""
    data = []
    errors = []
    for cur_dir, dirnames, filenames in os.walk(root_dir):
        dirnames[:] = sorted(d for d in dirnames if d != "obj-lua")
        for filename in sorted(filenames):
            if not fnmatch(filename, lua_fnmatch):
                continue
            lua_path = os.path.join(cur_dir, filename)
            try:
                data.extend(parse_lua_content_file(lua_path))
            except Exception as err:
                errors.append(
                    "Problem reading file {}, reason: {}".format(
                        lua_path, err))
    return (data, errors)
