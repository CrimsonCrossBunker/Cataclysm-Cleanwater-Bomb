#!/usr/bin/env python3
"""Unit tests for lang/validate_pot.py."""

from __future__ import annotations

from pathlib import Path
import tempfile
import unittest

import validate_pot


SAMPLE_POT = """\
msgid ""
msgstr ""
"Content-Type: text/plain; charset=UTF-8\\n"

#: src/domains/game/game_io_snapshots.cpp:201
msgid "Saving game, this may take a while."
msgstr ""

#: src/legacy_frontends/main_menu.cpp:10
msgid "Line one "
"line two"
msgstr ""

#: src/top_level.cpp:5
msgid "Top level only"
msgstr ""

#: data/json/items/ammo.data.lua:429
msgctxt "stone"
msgid "rock"
msgstr ""

#~ msgid "obsolete entry"
#~ msgstr ""
"""


class ValidatePotTest(unittest.TestCase):
    def _write_pot(self, content: str) -> Path:
        tmp = tempfile.NamedTemporaryFile(
            mode="w", suffix=".pot", encoding="utf-8", delete=False
        )
        tmp.write(content)
        tmp.close()
        path = Path(tmp.name)
        self.addCleanup(path.unlink, missing_ok=True)
        return path

    def test_scan_pot_counts_categories_and_sentinels(self) -> None:
        pot = self._write_pot(SAMPLE_POT)
        stats = validate_pot.scan_pot(
            pot,
            ("Saving game, this may take a while.", "Line one line two"),
        )
        self.assertEqual(stats.total_entries, 4)
        self.assertEqual(stats.cpp_entries, 3)
        self.assertEqual(stats.cpp_subdir_entries, 2)
        self.assertEqual(stats.lua_entries, 1)
        self.assertEqual(
            stats.found_sentinels,
            frozenset(
                {"Saving game, this may take a while.", "Line one line two"}
            ),
        )

    def test_main_accepts_healthy_pot(self) -> None:
        pot = self._write_pot(SAMPLE_POT)
        rc = validate_pot.main(
            [
                str(pot),
                "--min-total",
                "4",
                "--min-cpp",
                "3",
                "--min-cpp-subdir",
                "2",
                "--min-lua",
                "1",
                "--sentinel",
                "Saving game, this may take a while.",
            ]
        )
        self.assertEqual(rc, 0)

    def test_main_rejects_missing_cpp_subdirs(self) -> None:
        pot = self._write_pot(SAMPLE_POT)
        rc = validate_pot.main(
            [
                str(pot),
                "--min-total",
                "4",
                "--min-cpp",
                "3",
                "--min-cpp-subdir",
                "3",
                "--min-lua",
                "1",
                "--sentinel",
                "Saving game, this may take a while.",
            ]
        )
        self.assertEqual(rc, 1)

    def test_main_rejects_missing_sentinel(self) -> None:
        pot = self._write_pot(SAMPLE_POT)
        rc = validate_pot.main(
            [
                str(pot),
                "--min-total",
                "1",
                "--min-cpp",
                "1",
                "--min-cpp-subdir",
                "1",
                "--min-lua",
                "1",
                "--sentinel",
                "Nonexistent UI String",
            ]
        )
        self.assertEqual(rc, 1)


if __name__ == "__main__":
    unittest.main()
