#!/usr/bin/env python3
"""Split, partition, and merge modular CCB translation templates and PO files.

Subcommands:
  split     Split a master cataclysm-dda.pot into deterministic core/ and
            mods/ POT files with a 1:1 partition guarantee and manifest.json.
  split-po  Partition an existing monolithic .po file into matching core/ and
            mods/ .po files using an index built from split POT sources.
  merge     Validate each module .po per locale, merge healthy modules back
            into lang/po/<locale>.po, and record .pot_total_strings.
"""

from __future__ import annotations

import argparse
from collections import defaultdict
from dataclasses import dataclass
import json
from pathlib import Path
import shutil
import subprocess
import sys

CORE_UI_PREFIXES = ("src/", "data/json/ui/", "data/core/")
CORE_ITEMS_PREFIXES = (
    "data/json/items/",
    "data/mods/dda/generic_items/",
    "data/mods/dda/inherited_items/",
    "data/mods/dda/book_items/",
    "data/mods/dda/active_items/",
    "data/mods/dda/item",
)
CORE_WORLD_PREFIXES = (
    "data/json/furniture_and_terrain/",
    "data/json/mapgen",
    "data/json/overmap",
    "data/json/monsters/",
    "data/json/monster",
    "data/json/vehicle",
    "data/mods/dda/vehicles",
    "data/mods/dda/mapgen",
    "data/mods/dda/monsters",
    "data/mods/dda/furniture",
    "data/mods/dda/terrain",
)
CORE_NPCS_PREFIXES = (
    "data/json/npcs/",
    "data/json/talk",
    "data/mods/dda/npcs",
    "data/mods/dda/speech.lua",
)
CORE_SNIPPETS_PREFIXES = (
    "data/mods/dda/snippets",
    "data/json/snippets",
)

DEDICATED_MODS = (
    "Isolation-Protocol",
    "FuturismCataclysmLegacy",
    "Xedra_Evolved",
    "Magiclysm",
    "aftershock_exoplanet",
    "MindOverMatter",
    "DinoMod",
    "Sky_Island",
    "hunvre",
    "innawood",
    "XedraWood",
    "alt_map_key",
    "Sorcerer",
    "BombasticPerks",
)

REQUIRED_LOCALES = ("zh_CN", "zh_TW", "es_ES", "es_AR", "pt", "pt_BR")


@dataclass(frozen=True)
class PoEntry:
    comments: tuple[str, ...]
    refs: tuple[str, ...]
    body_lines: tuple[str, ...]
    msgctxt: str | None
    msgid: str
    is_plural: bool
    is_translated: bool
    is_obsolete: bool

    @property
    def key(self) -> tuple[str | None, str]:
        return (self.msgctxt, self.msgid)


def _unescape_po(quoted: str) -> str:
    quoted = quoted.strip()
    if len(quoted) < 2 or quoted[0] != '"' or quoted[-1] != '"':
        return ""
    raw = quoted[1:-1]
    escapes = {
        "n": "\n",
        "t": "\t",
        "r": "\r",
        '"': '"',
        "\\": "\\",
    }
    out: list[str] = []
    i = 0
    while i < len(raw):
        ch = raw[i]
        if ch == "\\" and i + 1 < len(raw):
            out.append(escapes.get(raw[i + 1], raw[i + 1]))
            i += 2
        else:
            out.append(ch)
            i += 1
    return "".join(out)


def _parse_block(block: str) -> PoEntry | None:
    lines = [ln for ln in block.splitlines() if ln]
    if not lines:
        return None
    if all(ln.startswith("#") for ln in lines):
        return None

    comments: list[str] = []
    refs: list[str] = []
    body_lines: list[str] = []
    is_obsolete = False

    msgctxt_parts: list[str] | None = None
    msgid_parts: list[str] = []
    msgstr_singular_parts: list[str] = []
    msgstr_plural_parts: dict[int, list[str]] = {}
    is_plural = False
    section: str | None = None
    plural_idx = -1

    for line in lines:
        if line.startswith("#~"):
            is_obsolete = True
            body_lines.append(line)
            continue
        if not body_lines and line.startswith("#: "):
            refs.extend(line[3:].split())
            continue
        if not body_lines and line.startswith("#"):
            comments.append(line)
            continue

        body_lines.append(line)
        if line.startswith("msgctxt "):
            msgctxt_parts = [_unescape_po(line[8:])]
            section = "msgctxt"
        elif line.startswith("msgid "):
            msgid_parts = [_unescape_po(line[6:])]
            section = "msgid"
        elif line.startswith("msgid_plural "):
            is_plural = True
            section = "msgid_plural"
        elif line.startswith("msgstr["):
            is_plural = True
            close = line.find("]")
            if close > 7 and line[7:close].isdigit():
                plural_idx = int(line[7:close])
                after = line[close + 1 :].strip()
                msgstr_plural_parts[plural_idx] = [_unescape_po(after)]
                section = "msgstr_plural"
            else:
                section = None
        elif line.startswith("msgstr "):
            msgstr_singular_parts = [_unescape_po(line[7:])]
            section = "msgstr"
        elif line.startswith('"'):
            val = _unescape_po(line)
            if section == "msgctxt" and msgctxt_parts is not None:
                msgctxt_parts.append(val)
            elif section == "msgid":
                msgid_parts.append(val)
            elif section == "msgstr":
                msgstr_singular_parts.append(val)
            elif section == "msgstr_plural" and plural_idx >= 0:
                msgstr_plural_parts[plural_idx].append(val)

    msgctxt = "".join(msgctxt_parts) if msgctxt_parts is not None else None
    msgid = "".join(msgid_parts)
    if is_plural:
        translated = any(
            "".join(parts) != "" for parts in msgstr_plural_parts.values()
        )
    else:
        translated = "".join(msgstr_singular_parts) != ""

    return PoEntry(
        comments=tuple(comments),
        refs=tuple(refs),
        body_lines=tuple(body_lines),
        msgctxt=msgctxt,
        msgid=msgid,
        is_plural=is_plural,
        is_translated=translated,
        is_obsolete=is_obsolete,
    )


def parse_po_file(path: Path) -> tuple[str, list[PoEntry]]:
    text = path.read_text(encoding="utf-8").replace("\r\n", "\n")
    raw_blocks = text.split("\n\n")
    header = ""
    entries: list[PoEntry] = []

    for block in raw_blocks:
        stripped = block.strip()
        if not stripped:
            continue
        parsed = _parse_block(stripped)
        if parsed is None:
            continue
        if not header and parsed.msgctxt is None and parsed.msgid == "":
            header = "\n".join(parsed.comments + parsed.body_lines)
            continue
        if parsed.is_obsolete or parsed.msgid == "":
            continue
        entries.append(parsed)

    if not header:
        header = (
            'msgid ""\n'
            'msgstr ""\n'
            '"Content-Type: text/plain; charset=UTF-8\\n"\n'
            '"Content-Transfer-Encoding: 8bit\\n"'
        )
    return header, entries


def _normalize_refs(
    refs: tuple[str, ...], strip_line_numbers: bool
) -> list[str]:
    cleaned: list[str] = []
    seen: set[str] = set()
    for ref in refs:
        item = ref.split(":", 1)[0] if strip_line_numbers else ref
        if item not in seen:
            seen.add(item)
            cleaned.append(item)
    non_tmp = [r for r in cleaned if not r.startswith("/tmp/")]
    return non_tmp if non_tmp else cleaned


def _ref_paths(refs: tuple[str, ...]) -> list[str]:
    paths = [r.split(":", 1)[0] for r in refs]
    non_tmp = [p for p in paths if not p.startswith("/tmp/")]
    return non_tmp if non_tmp else paths


def _extract_other_mod(file_path: str) -> str | None:
    if not file_path.startswith("data/mods/"):
        return None
    parts = file_path.split("/", 3)
    if len(parts) < 3 or parts[2] == "dda":
        return None
    return parts[2]


def classify_entry(refs: tuple[str, ...]) -> str:
    paths = _ref_paths(refs)
    if any(p.startswith(CORE_UI_PREFIXES) for p in paths):
        return "core/01_engine_ui.pot"
    if any(p.startswith(CORE_ITEMS_PREFIXES) for p in paths):
        return "core/02_items.pot"
    if any(p.startswith(CORE_WORLD_PREFIXES) for p in paths):
        return "core/03_world_and_creatures.pot"
    if any(p.startswith(CORE_NPCS_PREFIXES) for p in paths):
        return "core/05_npcs_and_dialogue.pot"
    if any(p.startswith(CORE_SNIPPETS_PREFIXES) for p in paths):
        return "core/06_snippets_and_lore.pot"

    mods: set[str] = set()
    has_core = False
    for path in paths:
        mod_name = _extract_other_mod(path)
        if mod_name is None:
            has_core = True
        else:
            mods.add(mod_name)

    if has_core or not mods:
        return "core/04_character_and_gameplay.pot"

    for dedicated in DEDICATED_MODS:
        if dedicated in mods:
            return f"mods/{dedicated}.pot"
    return "mods/other_mods.pot"


def _format_ref_lines(refs: list[str]) -> list[str]:
    if not refs:
        return []
    lines: list[str] = []
    current = "#:"
    for ref in refs:
        if len(current) > 2 and len(current) + 1 + len(ref) > 78:
            lines.append(current)
            current = f"#: {ref}"
        else:
            current = f"{current} {ref}"
    lines.append(current)
    return lines


def _format_entry(entry: PoEntry, strip_line_numbers: bool) -> str:
    refs = _normalize_refs(entry.refs, strip_line_numbers=strip_line_numbers)
    lines = list(entry.comments)
    lines.extend(_format_ref_lines(refs))
    lines.extend(entry.body_lines)
    return "\n".join(lines)


def _clean_subdir_files(base_dir: Path, suffix: str) -> None:
    for sub in ("core", "mods"):
        sub_dir = base_dir / sub
        if sub_dir.is_dir():
            for existing in sub_dir.glob(f"*{suffix}"):
                existing.unlink()


def _write_po_bundle(
    out_path: Path,
    header: str,
    entries: list[PoEntry],
    strip_line_numbers: bool,
) -> None:
    out_path.parent.mkdir(parents=True, exist_ok=True)
    chunks = [header]
    for entry in entries:
        chunks.append(_format_entry(entry, strip_line_numbers))
    out_path.write_text("\n\n".join(chunks) + "\n", encoding="utf-8")


def cmd_split(args: argparse.Namespace) -> int:
    if not args.input_pot.is_file():
        print(f"ERROR: POT file not found: {args.input_pot}", file=sys.stderr)
        return 1

    header, entries = parse_po_file(args.input_pot)
    seen_keys: set[tuple[str | None, str]] = set()
    buckets: dict[str, list[PoEntry]] = defaultdict(list)

    for entry in entries:
        if entry.key in seen_keys:
            print(
                f"ERROR: duplicate key {entry.key!r} in {args.input_pot}",
                file=sys.stderr,
            )
            return 1
        seen_keys.add(entry.key)
        buckets[classify_entry(entry.refs)].append(entry)

    total_split = sum(len(v) for v in buckets.values())
    if total_split != len(entries):
        print(
            f"ERROR: partition mismatch {total_split} != {len(entries)}",
            file=sys.stderr,
        )
        return 1

    output_dir: Path = args.output_dir
    output_dir.mkdir(parents=True, exist_ok=True)
    _clean_subdir_files(output_dir, ".pot")

    file_stats: list[dict[str, object]] = []
    for rel_path in sorted(buckets):
        group = buckets[rel_path]
        _write_po_bundle(
            output_dir / rel_path,
            header,
            group,
            strip_line_numbers=args.strip_line_numbers,
        )
        file_stats.append({"path": rel_path, "entries": len(group)})

    manifest = {
        "schema_version": 1,
        "total_entries": len(entries),
        "file_count": len(file_stats),
        "files": file_stats,
    }
    manifest_text = json.dumps(manifest, indent=2) + "\n"
    if args.stats_json is not None:
        args.stats_json.parent.mkdir(parents=True, exist_ok=True)
        args.stats_json.write_text(manifest_text, encoding="utf-8")

    print(
        f"OK: split {len(entries)} entries into {len(file_stats)} files "
        f"under {output_dir}"
    )
    return 0


def _build_source_index(
    sources_dir: Path,
) -> dict[tuple[str | None, str], str]:
    index: dict[tuple[str | None, str], str] = {}
    for sub in ("core", "mods"):
        sub_dir = sources_dir / sub
        if not sub_dir.is_dir():
            continue
        for pot_file in sorted(sub_dir.glob("*.pot")):
            rel_po = f"{sub}/{pot_file.stem}.po"
            _, entries = parse_po_file(pot_file)
            for entry in entries:
                index[entry.key] = rel_po
    return index


def cmd_split_po(args: argparse.Namespace) -> int:
    if not args.input_po.is_file():
        print(f"ERROR: PO file not found: {args.input_po}", file=sys.stderr)
        return 1
    index = _build_source_index(args.sources_dir)
    if not index:
        print(
            f"ERROR: no source .pot files found in {args.sources_dir}",
            file=sys.stderr,
        )
        return 1

    header, entries = parse_po_file(args.input_po)
    buckets: dict[str, list[PoEntry]] = defaultdict(list)
    input_translated = 0
    matched_translated = 0
    unmatched_translated = 0

    for entry in entries:
        if entry.is_translated:
            input_translated += 1
        elif args.skip_untranslated:
            continue
        target = index.get(entry.key)
        if target is None:
            if entry.is_translated:
                unmatched_translated += 1
            continue
        if entry.is_translated:
            matched_translated += 1
        buckets[target].append(entry)

    output_dir: Path = args.output_dir
    output_dir.mkdir(parents=True, exist_ok=True)
    _clean_subdir_files(output_dir, ".po")

    all_targets = sorted(set(index.values()))
    written = 0
    for rel_po in all_targets:
        group = buckets.get(rel_po, [])
        if args.skip_untranslated and not group:
            continue
        _write_po_bundle(
            output_dir / rel_po,
            header,
            group,
            strip_line_numbers=args.strip_line_numbers,
        )
        written += 1

    print(
        f"OK: {args.input_po.name}: input_translated={input_translated}, "
        f"matched={matched_translated}, unmatched={unmatched_translated}, "
        f"files={written}"
    )
    return 0


def _validate_po_with_msgfmt(po_path: Path) -> bool:
    result = subprocess.run(
        ["msgfmt", "-c", "-o", "/dev/null", str(po_path)],
        capture_output=True,
        text=True,
    )
    if result.returncode != 0:
        msg = (result.stderr or result.stdout).strip().splitlines()
        detail = msg[0] if msg else f"exit {result.returncode}"
        print(
            f"::warning file={po_path}::Skipping invalid module PO ({detail})",
            file=sys.stderr,
        )
        return False
    return True


def cmd_merge(args: argparse.Namespace) -> int:
    repo_dir: Path = args.translations_repo_dir
    translations_root = repo_dir / "translations"
    if not translations_root.is_dir():
        print(
            f"ERROR: translations directory not found: {translations_root}",
            file=sys.stderr,
        )
        return 1

    output_dir: Path = args.output_po_dir
    output_dir.mkdir(parents=True, exist_ok=True)
    for stale in output_dir.glob("*.po"):
        stale.unlink()

    valid_locales: list[str] = []
    skipped_modules = 0

    locale_dirs = sorted(p for p in translations_root.iterdir() if p.is_dir())
    for locale_dir in locale_dirs:
        locale = locale_dir.name
        module_files: list[Path] = []
        for sub in ("core", "mods"):
            sub_dir = locale_dir / sub
            if sub_dir.is_dir():
                module_files.extend(sorted(sub_dir.glob("*.po")))
        if not module_files:
            continue

        healthy: list[Path] = []
        for mod_po in module_files:
            if mod_po.stat().st_size == 0:
                continue
            if _validate_po_with_msgfmt(mod_po):
                healthy.append(mod_po)
            else:
                skipped_modules += 1

        if not healthy:
            print(
                f"::warning::No valid module PO files left for {locale}",
                file=sys.stderr,
            )
            continue

        out_po = output_dir / f"{locale}.po"
        if len(healthy) == 1:
            shutil.copyfile(healthy[0], out_po)
        else:
            cmd = [
                "msgcat",
                "--use-first",
                "--no-wrap",
                "-o",
                str(out_po),
            ] + [str(p) for p in healthy]
            res = subprocess.run(cmd, capture_output=True, text=True)
            if res.returncode != 0:
                print(
                    f"::warning file={out_po}::msgcat failed for {locale}: "
                    f"{res.stderr.strip()}",
                    file=sys.stderr,
                )
                out_po.unlink(missing_ok=True)
                continue

        if _validate_po_with_msgfmt(out_po) and out_po.stat().st_size > 0:
            valid_locales.append(locale)
        else:
            out_po.unlink(missing_ok=True)

    missing_required = [
        loc for loc in REQUIRED_LOCALES if loc not in valid_locales
    ]
    if missing_required:
        missing_str = ", ".join(missing_required)
        print(
            f"ERROR: missing required locale(s): {missing_str}",
            file=sys.stderr,
        )
        return 1
    if len(valid_locales) < args.min_locales:
        print(
            f"ERROR: expected >= {args.min_locales} locales, "
            f"merged {len(valid_locales)}",
            file=sys.stderr,
        )
        return 1

    manifest_path = repo_dir / "sources" / "manifest.json"
    if manifest_path.is_file():
        manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
        total_entries = int(manifest.get("total_entries", 0))
        if total_entries > 0:
            (output_dir / ".pot_total_strings").write_text(
                f"{total_entries}\n", encoding="utf-8"
            )

    print(
        f"OK: merged {len(valid_locales)} locales into {output_dir} "
        f"(skipped_modules={skipped_modules})"
    )
    return 0


def parse_args(argv: list[str]) -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description="Split, partition, and merge modular CCB POT/PO files."
    )
    sub = parser.add_subparsers(dest="command", required=True)

    p_split = sub.add_parser("split", help="Split master POT into modules.")
    p_split.add_argument("input_pot", type=Path)
    p_split.add_argument("--output-dir", type=Path, required=True)
    p_split.add_argument("--strip-line-numbers", action="store_true")
    p_split.add_argument("--stats-json", type=Path, default=None)
    p_split.set_defaults(func=cmd_split)

    p_po = sub.add_parser("split-po", help="Split a monolithic PO file.")
    p_po.add_argument("input_po", type=Path)
    p_po.add_argument("--sources-dir", type=Path, required=True)
    p_po.add_argument("--output-dir", type=Path, required=True)
    p_po.add_argument("--strip-line-numbers", action="store_true")
    p_po.add_argument("--skip-untranslated", action="store_true")
    p_po.set_defaults(func=cmd_split_po)

    p_merge = sub.add_parser("merge", help="Merge modular POs per locale.")
    p_merge.add_argument("translations_repo_dir", type=Path)
    p_merge.add_argument("--output-po-dir", type=Path, required=True)
    p_merge.add_argument("--min-locales", type=int, default=20)
    p_merge.set_defaults(func=cmd_merge)

    return parser.parse_args(argv)


def main(argv: list[str] | None = None) -> int:
    args = parse_args(sys.argv[1:] if argv is None else argv)
    return args.func(args)


if __name__ == "__main__":
    sys.exit(main())
