#!/usr/bin/env python3
"""Unit tests for lang/split_pot.py."""

from __future__ import annotations

import json
from pathlib import Path
import shutil
import tempfile
import unittest

import split_pot


SAMPLE_POT = """\
msgid ""
msgstr ""
"Content-Type: text/plain; charset=UTF-8\\n"
"Content-Transfer-Encoding: 8bit\\n"

#: src/main.cpp:42 data/json/items/food.data.lua:10
msgid "UI beats items"
msgstr ""

#: data/json/items/ammo.data.lua:12 data/mods/Magiclysm/items.lua:9
msgid "Core item beats mod"
msgstr ""

#: data/json/monsters/zeds.data.lua:5
msgid "Zombie"
msgstr ""

#: data/json/npcs/talk.data.lua:20
msgid "Hello survivor"
msgstr ""

#: data/mods/dda/snippets_hints_logs_storms.lua:8
msgid "A faded note"
msgstr ""

#: data/json/professions.data.lua:15
msgid "Survivor"
msgstr ""

#: data/mods/Magiclysm/spells.data.lua:3
#: data/mods/UnknownCoolMod/extra.lua:4
msgid "Arcane Bolt"
msgstr ""

#: data/mods/UnknownCoolMod/misc.lua:11
msgctxt "mod_ctx"
msgid "Strange Widget"
msgid_plural "Strange Widgets"
msgstr[0] ""
msgstr[1] ""

#~ msgid "obsolete"
#~ msgstr ""
"""


SAMPLE_ZH_PO = """\
msgid ""
msgstr ""
"Language: zh_CN\\n"
"Content-Type: text/plain; charset=UTF-8\\n"
"Plural-Forms: nplurals=1; plural=0;\\n"

#: src/main.cpp:42
msgid "UI beats items"
msgstr "界面优先于物品"

#: data/json/items/ammo.data.lua:12
msgid "Core item beats mod"
msgstr ""

#: data/mods/UnknownCoolMod/misc.lua:11
msgctxt "mod_ctx"
msgid "Strange Widget"
msgid_plural "Strange Widgets"
msgstr[0] "奇怪装置"

#: data/json/professions.data.lua:15
msgid "Survivor"
msgstr "幸存者"
"""


class SplitPotTest(unittest.TestCase):
    def _tmp_dir(self) -> Path:
        path = Path(tempfile.mkdtemp(prefix="ccb-split-pot-"))
        self.addCleanup(shutil.rmtree, path, ignore_errors=True)
        return path

    def test_split_partitions_exact_and_strips_lines(self) -> None:
        root = self._tmp_dir()
        pot = root / "master.pot"
        pot.write_text(SAMPLE_POT, encoding="utf-8")
        out_dir = root / "sources"
        manifest_path = out_dir / "manifest.json"

        rc = split_pot.main(
            [
                "split",
                str(pot),
                "--output-dir",
                str(out_dir),
                "--strip-line-numbers",
                "--stats-json",
                str(manifest_path),
            ]
        )
        self.assertEqual(rc, 0)
        manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
        self.assertEqual(manifest["total_entries"], 8)

        ui_text = (out_dir / "core/01_engine_ui.pot").read_text("utf-8")
        self.assertIn("UI beats items", ui_text)
        self.assertIn("#: src/main.cpp data/json/items/food.data.lua", ui_text)
        self.assertNotIn(":42", ui_text)

        items_text = (out_dir / "core/02_items.pot").read_text("utf-8")
        self.assertIn("Core item beats mod", items_text)

        world_path = out_dir / "core/03_world_and_creatures.pot"
        world = world_path.read_text("utf-8")
        self.assertIn("Zombie", world)

        char = (out_dir / "core/04_character_and_gameplay.pot").read_text(
            "utf-8"
        )
        self.assertIn("Survivor", char)

        npcs = (out_dir / "core/05_npcs_and_dialogue.pot").read_text("utf-8")
        self.assertIn("Hello survivor", npcs)

        lore = (out_dir / "core/06_snippets_and_lore.pot").read_text("utf-8")
        self.assertIn("A faded note", lore)

        magic = (out_dir / "mods/Magiclysm.pot").read_text("utf-8")
        self.assertIn("Arcane Bolt", magic)

        other = (out_dir / "mods/other_mods.pot").read_text("utf-8")
        self.assertIn("Strange Widget", other)

    def test_split_po_skips_untranslated_and_keeps_plural_ctx(self) -> None:
        root = self._tmp_dir()
        pot = root / "master.pot"
        pot.write_text(SAMPLE_POT, encoding="utf-8")
        sources = root / "sources"
        self.assertEqual(
            split_pot.main(
                [
                    "split",
                    str(pot),
                    "--output-dir",
                    str(sources),
                    "--strip-line-numbers",
                ]
            ),
            0,
        )

        zh_po = root / "zh_CN.po"
        zh_po.write_text(SAMPLE_ZH_PO, encoding="utf-8")
        out_zh = root / "out_zh"
        rc = split_pot.main(
            [
                "split-po",
                str(zh_po),
                "--sources-dir",
                str(sources),
                "--output-dir",
                str(out_zh),
                "--strip-line-numbers",
                "--skip-untranslated",
            ]
        )
        self.assertEqual(rc, 0)
        self.assertFalse((out_zh / "core/02_items.po").exists())
        ui_po = (out_zh / "core/01_engine_ui.po").read_text("utf-8")
        self.assertIn("界面优先于物品", ui_po)
        self.assertIn("Plural-Forms: nplurals=1; plural=0;", ui_po)
        other_po = (out_zh / "mods/other_mods.po").read_text("utf-8")
        self.assertIn('msgctxt "mod_ctx"', other_po)
        self.assertIn('msgid_plural "Strange Widgets"', other_po)
        self.assertIn('msgstr[0] "奇怪装置"', other_po)

    @unittest.skipUnless(
        shutil.which("msgfmt") and shutil.which("msgcat"),
        "gettext tools required",
    )
    def test_merge_skips_only_broken_module_and_writes_total(self) -> None:
        root = self._tmp_dir()
        sources = root / "sources"
        sources.mkdir()
        (sources / "manifest.json").write_text(
            json.dumps({"total_entries": 42}), encoding="utf-8"
        )
        header = (
            'msgid ""\n'
            'msgstr ""\n'
            '"Content-Type: text/plain; charset=UTF-8\\n"\n'
            '"Plural-Forms: nplurals=1; plural=0;\\n"\n\n'
        )
        for loc in split_pot.REQUIRED_LOCALES:
            core_dir = root / "translations" / loc / "core"
            mods_dir = root / "translations" / loc / "mods"
            core_dir.mkdir(parents=True)
            mods_dir.mkdir(parents=True)
            (core_dir / "01_engine_ui.po").write_text(
                header + f'msgid "hi"\nmsgstr "ok-{loc}"\n',
                encoding="utf-8",
            )
        # Break only one module for zh_CN; healthy core file must survive.
        (root / "translations/zh_CN/mods/broken.po").write_text(
            header + 'msgid "line\\n"\nmsgstr "no_newline"\n',
            encoding="utf-8",
        )
        out_po = root / "merged"
        rc = split_pot.main(
            [
                "merge",
                str(root),
                "--output-po-dir",
                str(out_po),
                "--min-locales",
                "6",
            ]
        )
        self.assertEqual(rc, 0)
        merged_zh = (out_po / "zh_CN.po").read_text("utf-8")
        self.assertIn("ok-zh_CN", merged_zh)
        self.assertNotIn("no_newline", merged_zh)
        self.assertEqual(
            (out_po / ".pot_total_strings").read_text("utf-8").strip(), "42"
        )


if __name__ == "__main__":
    unittest.main()
