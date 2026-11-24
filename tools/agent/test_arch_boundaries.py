from __future__ import annotations

from pathlib import Path
import sys
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "agent"))

from check_arch_boundaries import (  # noqa: E402
    HARD_MAX_LINES,
    check_repository,
)


def write_fixture(base: Path, rel: str, content: str) -> None:
    target = base / rel
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_text(content, encoding="utf-8")


class ArchBoundariesTests(unittest.TestCase):
    def test_live_repository_passes(self) -> None:
        report = check_repository(ROOT)
        self.assertEqual(report.errors, [])

    def test_upward_and_forbidden_includes_fail(self) -> None:
        with tempfile.TemporaryDirectory(prefix="ccb_arch_inc_") as tmp:
            base = Path(tmp)
            write_fixture(base, "src/core/bad.h", '#include "protocol/handles.h"\n')
            write_fixture(base, "src/sim/bad_ui.cpp", '#include "cata_imgui.h"\n#include <SDL3/SDL.h>\n')
            report = check_repository(base)
            self.assertGreaterEqual(len(report.errors), 3)

    def test_forbidden_globals_and_ui_calls_in_sim_checked_outside_comments(self) -> None:
        with tempfile.TemporaryDirectory(prefix="ccb_arch_sym_") as tmp:
            base = Path(tmp)
            write_fixture(
                base,
                "src/sim/good.cpp",
                '// Never call g->u or get_map() or query_yn("x");\nconst char *s = "get_avatar()";\n',
            )
            ok_report = check_repository(base)
            self.assertEqual(ok_report.errors, [])

            write_fixture(
                base,
                "src/sim/bad.cpp",
                "void f() { auto &m = get_map(); if (query_yn(\"ok\")) { g->uquit = 0; } }\n",
            )
            bad_report = check_repository(base)
            joined = "\n".join(bad_report.errors)
            self.assertIn("get_map()", joined)
            self.assertIn("query_yn()", joined)
            self.assertIn("g->", joined)

    def test_hard_line_limit_fails(self) -> None:
        with tempfile.TemporaryDirectory(prefix="ccb_arch_len_") as tmp:
            base = Path(tmp)
            write_fixture(base, "src/sim/too_big.cpp", "// line\n" * (HARD_MAX_LINES + 1))
            report = check_repository(base)
            self.assertTrue(any("exceeds hard limit" in err for err in report.errors))

    def test_activities_layer_enforces_line_limit_and_allows_legacy_includes(self) -> None:
        with tempfile.TemporaryDirectory(prefix="ccb_arch_act_") as tmp:
            base = Path(tmp)
            write_fixture(base, "src/activities/ok.cpp", '#include "activity_actor.h"\n')
            write_fixture(
                base,
                "src/legacy_frontends/big_legacy.cpp",
                "// line\n" * (HARD_MAX_LINES + 1),
            )
            ok_report = check_repository(base)
            self.assertEqual(ok_report.errors, [])

            write_fixture(
                base,
                "src/activities/too_big.cpp",
                "// line\n" * (HARD_MAX_LINES + 1),
            )
            bad_report = check_repository(base)
            self.assertTrue(
                any("src/activities/too_big.cpp" in err and "exceeds hard limit" in err for err in bad_report.errors)
            )

    def test_frozen_render3d_caller_fails(self) -> None:
        with tempfile.TemporaryDirectory(prefix="ccb_arch_3d_") as tmp:
            base = Path(tmp)
            write_fixture(base, "src/new_caller.cpp", '#include "render3d.h"\n')
            report = check_repository(base)
            self.assertTrue(any("render3d.h" in err for err in report.errors))

    def test_obj_lua_path_rejected(self) -> None:
        with tempfile.TemporaryDirectory(prefix="ccb_arch_obj_") as tmp:
            bad_root = Path(tmp) / "obj-lua"
            bad_root.mkdir()
            with self.assertRaisesRegex(ValueError, "obj-lua"):
                check_repository(bad_root)


if __name__ == "__main__":
    unittest.main()
