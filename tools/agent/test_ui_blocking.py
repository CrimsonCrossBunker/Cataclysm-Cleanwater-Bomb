from __future__ import annotations

import contextlib
import io
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest import mock


ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "agent"))

import check_ui_blocking  # noqa: E402
from check_ui_blocking import (  # noqa: E402
    GLOBAL_ENTRY_POINTS,
    check_repository,
    scan_core_file,
    write_budget,
)


HOOK_STUB = (
    '#include "core/ui_prompt_hook.h"\n'
    "bool probe() {\n"
    "    return ccb::core::has_active_ui_prompt_hook();\n"
    "}\n"
)


def write_fixture(base: Path, rel: str, content: str) -> None:
    target = base / rel
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_text(content, encoding="utf-8")


def populate_all_global_hooks(base: Path) -> None:
    for rel in GLOBAL_ENTRY_POINTS:
        write_fixture(base, rel, HOOK_STUB)


class UiBlockingAuditTests(unittest.TestCase):
    def test_missing_global_modal_hook_fails_check(self) -> None:
        with tempfile.TemporaryDirectory(prefix="ccb_ui_hook_") as tmp:
            base = Path(tmp)
            populate_all_global_hooks(base)
            # Strip hook from one of the 5 global modal entry points.
            write_fixture(base, "src/popup.cpp", "void plain_popup() {}\n")
            write_fixture(base, "src/do_turn.cpp", "void turn() {}\n")
            write_budget(base)

            report = check_repository(base)
            self.assertFalse(report.passed)
            self.assertEqual(report.global_hooks_present, 4)
            self.assertTrue(
                any("src/popup.cpp" in err for err in report.errors)
            )

    def test_all_global_hooks_and_within_budget_pass_check(self) -> None:
        with tempfile.TemporaryDirectory(prefix="ccb_ui_pass_") as tmp:
            base = Path(tmp)
            populate_all_global_hooks(base)
            write_fixture(
                base,
                "src/do_turn.cpp",
                '#include "core/ui_prompt_hook.h"\n'
                "void step() {\n"
                '    if (auto ans = ccb::core::try_headless_confirm_yn('
                '"s", "q")) { return; }\n'
                '    if (query_yn("ok")) {}\n'
                "}\n",
            )
            write_fixture(
                base,
                "src/activities/p1_craft.cpp",
                "void act() { uilist m; }\n",
            )
            write_budget(base)

            # Improving below legacy budget and above guard minimum passes.
            write_fixture(
                base,
                "src/do_turn.cpp",
                '#include "core/ui_prompt_hook.h"\n'
                "void step() {\n"
                '    if (auto ans = ccb::core::try_headless_confirm_yn('
                '"s", "q")) { return; }\n'
                '    if (ccb::core::has_active_ui_prompt_hook()) { return; }\n'
                "}\n",
            )
            report = check_repository(base)
            self.assertTrue(report.passed, msg=report.errors)
            self.assertEqual(report.global_hooks_present, 5)
            self.assertEqual(report.total_legacy_calls, 1)
            self.assertEqual(report.total_headless_guards, 2)

            buf = io.StringIO()
            with mock.patch.object(
                sys,
                "argv",
                [
                    "check_ui_blocking.py",
                    "--root",
                    str(base),
                    "--check",
                    "--json",
                ],
            ):
                with contextlib.redirect_stdout(buf):
                    rc = check_ui_blocking.main()
            self.assertEqual(rc, 0)
            parsed = json.loads(buf.getvalue())
            self.assertTrue(parsed["ok"])
            self.assertEqual(parsed["global_hooks"]["present"], 5)
            self.assertEqual(parsed["totals"]["total_legacy_calls"], 1)
            self.assertEqual(parsed["totals"]["total_headless_guards"], 2)

    def test_unbudgeted_query_yn_fails_check(self) -> None:
        with tempfile.TemporaryDirectory(prefix="ccb_ui_reg_") as tmp:
            base = Path(tmp)
            populate_all_global_hooks(base)
            write_fixture(base, "src/melee.cpp", "void hit() {}\n")
            write_budget(base)

            write_fixture(
                base,
                "src/melee.cpp",
                'void hit() { if (query_yn("really?")) {} }\n',
            )
            report = check_repository(base)
            self.assertFalse(report.passed)
            self.assertTrue(
                any(
                    "src/melee.cpp" in err and "legacy_calls" in err
                    for err in report.errors
                )
            )

            # New unbudgeted activity file with legacy call also fails.
            write_fixture(base, "src/melee.cpp", "void hit() {}\n")
            write_fixture(
                base,
                "src/activities/p9_new.cpp",
                'void act() { query_yn("x"); }\n',
            )
            report2 = check_repository(base)
            self.assertFalse(report2.passed)
            self.assertTrue(
                any(
                    "src/activities/p9_new.cpp" in err
                    for err in report2.errors
                )
            )

    def test_removing_headless_guard_fails_check(self) -> None:
        with tempfile.TemporaryDirectory(prefix="ccb_ui_guard_") as tmp:
            base = Path(tmp)
            populate_all_global_hooks(base)
            write_fixture(
                base,
                "src/ranged.cpp",
                '#include "core/ui_prompt_hook.h"\n'
                "bool ask() {\n"
                '    if (auto v = ccb::core::try_headless_confirm_yn('
                '"r", "q")) { return *v; }\n'
                '    return query_yn("q");\n'
                "}\n",
            )
            write_budget(base)

            write_fixture(
                base,
                "src/ranged.cpp",
                'bool ask() { return query_yn("q"); }\n',
            )
            report = check_repository(base)
            self.assertFalse(report.passed)
            self.assertTrue(
                any(
                    "src/ranged.cpp" in err and "headless_guards" in err
                    for err in report.errors
                )
            )

    def test_comments_strings_and_includes_are_ignored(self) -> None:
        with tempfile.TemporaryDirectory(prefix="ccb_ui_ign_") as tmp:
            base = Path(tmp)
            populate_all_global_hooks(base)
            # Hook only inside comment/string must NOT count as global hook.
            write_fixture(
                base,
                "src/uilist.cpp",
                '#include "core/ui_prompt_hook.h"\n'
                "// ccb::core::has_active_ui_prompt_hook()\n"
                'const char *s = "ccb::core::dispatch_ui_prompt()";\n',
            )
            write_fixture(
                base,
                "src/game.cpp",
                '#include "uilist.h"\n'
                '#include "popup.h"\n'
                '#include "core/ui_prompt_hook.h"\n'
                '// query_yn("ignored"); uilist menu; popup("x");\n'
                '/* get_input_event(); string_input_popup_imgui p; */\n'
                'const char *msg = "popup(\\"x\\") query_yn(\\"y\\")";\n'
                "void clean() {}\n",
            )
            scan = scan_core_file(base, "src/game.cpp")
            self.assertEqual(scan.legacy_calls, 0)
            self.assertEqual(scan.headless_guards, 0)

            write_budget(base)
            report = check_repository(base)
            self.assertFalse(report.passed)
            self.assertTrue(
                any("src/uilist.cpp" in err for err in report.errors)
            )

    def test_input_popup_variable_named_popup_not_double_counted(self) -> None:
        with tempfile.TemporaryDirectory(prefix="ccb_ui_dup_") as tmp:
            base = Path(tmp)
            write_fixture(
                base,
                "src/activities/p1_fish_target.cpp",
                '#include "input_popup.h"\n'
                "void ask() {\n"
                '    number_input_popup<int> popup( 45, 0, "How many?" );\n'
                "    string_input_popup_imgui popup2( 50 );\n"
                "}\n",
            )
            scan = scan_core_file(base, "src/activities/p1_fish_target.cpp")
            self.assertEqual(scan.legacy_calls, 2)

    def test_obj_lua_path_rejected(self) -> None:
        with tempfile.TemporaryDirectory(prefix="ccb_ui_obj_") as tmp:
            bad_root = Path(tmp) / "obj-lua"
            bad_root.mkdir()
            with self.assertRaisesRegex(ValueError, "obj-lua"):
                check_repository(bad_root)


if __name__ == "__main__":
    unittest.main()
