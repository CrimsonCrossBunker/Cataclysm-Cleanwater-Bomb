from __future__ import annotations

from pathlib import Path
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "agent"))

import check_include_hygiene as cih  # noqa: E402


class IncludeHygieneTests(unittest.TestCase):
    def test_repo_manifest_valid(self) -> None:
        errors = cih.verify_manifest(
            ROOT / "ai/refactor/include-cleaner-protected.yml"
        )
        self.assertEqual(errors, [])

    def test_verify_manifest_detects_missing_macro(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            p = Path(tmp) / "manifest.yml"
            p.write_text(
                "schema_version: 1\npreserve_conditional_blocks: true\n"
                "protected_macros: [TILES]\nprotected_headers: [debug.h]\n",
                encoding="utf-8",
            )
            errors = cih.verify_manifest(p)
            self.assertTrue(errors)
            self.assertIn("_WIN32", errors[0])

    def test_find_conditional_include_lines_ignores_outer_guard_only(
        self,
    ) -> None:
        lines = [
            "#pragma once",
            "#ifndef CATA_SRC_SAMPLE_H",
            "#define CATA_SRC_SAMPLE_H",
            '#include "core/item_fwd.h"',
            "#ifdef TILES",
            '#include "cata_tiles.h"',
            "#else",
            '#include "cursesdef.h"',
            "#endif",
            '#include "character.h"',
            "#if defined(_WIN32)",
            "#include <windows.h>",
            "#endif",
            "#endif",
        ]
        cond = cih.find_conditional_include_lines(lines)
        self.assertEqual(cond, {6, 8, 12})

    def test_protected_headers_and_files(self) -> None:
        manifest = cih.load_manifest(
            ROOT / "ai/refactor/include-cleaner-protected.yml"
        )
        self.assertTrue(
            cih.is_protected_header('"legacy_frontends/sdltiles.h"', manifest)
        )
        self.assertTrue(cih.is_protected_header("<SDL3/SDL.h>", manifest))
        self.assertTrue(cih.is_protected_header("<windows.h>", manifest))
        self.assertFalse(cih.is_protected_header('"vehicle.h"', manifest))
        self.assertTrue(
            cih.is_protected_file("src/third-party/fmt/format.cc", manifest)
        )
        self.assertFalse(
            cih.is_protected_file("src/domains/items/item_x.cpp", manifest)
        )

    def test_parse_cleaner_removals_and_filter(self) -> None:
        manifest = cih.load_manifest(
            ROOT / "ai/refactor/include-cleaner-protected.yml"
        )
        sample = (
            '- "vehicle.h" @Line:4\n'
            '- "cata_tiles.h" @Line:6\n'
            '- "sdlsound.h" @Line:8\n'
            '+ "map.h"\n'
        )
        parsed = cih.parse_cleaner_removals(sample)
        self.assertEqual(
            parsed,
            [(4, '"vehicle.h"'), (6, '"cata_tiles.h"'), (8, '"sdlsound.h"')],
        )
        with tempfile.TemporaryDirectory() as tmp:
            p = Path(tmp) / "src/domains/a/b.cpp"
            p.parent.mkdir(parents=True)
            p.write_text(
                '#include "a.h"\n'
                '#include "b.h"\n'
                '#include "c.h"\n'
                '#include "vehicle.h"\n'
                "#ifdef TILES\n"
                '#include "cata_tiles.h"\n'
                "#endif\n"
                '#include "sdlsound.h"\n',
                encoding="utf-8",
            )
            safe = cih.filter_safe_removals(
                p, "src/domains/a/b.cpp", parsed, manifest
            )
            self.assertEqual(safe, [(4, '"vehicle.h"')])


if __name__ == "__main__":
    unittest.main()
