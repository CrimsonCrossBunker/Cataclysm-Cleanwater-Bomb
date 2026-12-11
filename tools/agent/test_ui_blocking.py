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
    ROOT_CORE_FILES,
    check_repository,
    list_core_files,
    scan_core_file,
    write_budget,
)


HOOK_STUB = (
    '#include "legacy_frontends/ui_prompt_hook.h"\n'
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
            write_fixture(
                base,
                "src/legacy_frontends/menus/popup.cpp",
                "void plain_popup() {}\n",
            )
            write_fixture(base, "src/do_turn.cpp", "void turn() {}\n")
            write_budget(base)

            report = check_repository(base)
            self.assertFalse(report.passed)
            self.assertEqual(report.global_hooks_present, 4)
            self.assertTrue(
                any(
                    "src/legacy_frontends/menus/popup.cpp" in err
                    for err in report.errors
                )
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
                "    if (auto ans = ccb::core::try_headless_confirm_yn("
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
                "    if (auto ans = ccb::core::try_headless_confirm_yn("
                '"s", "q")) { return; }\n'
                "    if (ccb::core::has_active_ui_prompt_hook()) { return; }\n"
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
                "    if (auto v = ccb::core::try_headless_confirm_yn("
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
                "src/legacy_frontends/menus/uilist.cpp",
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
                "/* get_input_event(); string_input_popup_imgui p; */\n"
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
                any(
                    "src/legacy_frontends/menus/uilist.cpp" in err
                    for err in report.errors
                )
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

    def test_check_cli_prints_formatted_audit_table(self) -> None:
        with tempfile.TemporaryDirectory(prefix="ccb_ui_tbl_") as tmp:
            base = Path(tmp)
            populate_all_global_hooks(base)
            write_fixture(
                base,
                "src/do_turn.cpp",
                '#include "core/ui_prompt_hook.h"\n'
                "void step() {\n"
                "    if (ccb::core::has_active_ui_prompt_hook()) { return; }\n"
                '    query_yn("ok");\n'
                "}\n",
            )
            write_fixture(
                base,
                "src/activities/p1_craft.cpp",
                "void act() {}\n",
            )
            write_budget(base)

            for cli_args in (
                ["check_ui_blocking.py", "--root", str(base), "--check"],
                ["check_ui_blocking.py", "--root", str(base)],
            ):
                stdout_buf = io.StringIO()
                stderr_buf = io.StringIO()
                with mock.patch.object(sys, "argv", cli_args):
                    with contextlib.redirect_stdout(stdout_buf):
                        with contextlib.redirect_stderr(stderr_buf):
                            rc = check_ui_blocking.main()
                self.assertEqual(rc, 0, msg=stderr_buf.getvalue())
                out = stdout_buf.getvalue()
                self.assertIn("File", out)
                self.assertIn("Legacy Calls", out)
                self.assertIn("Headless Guards", out)
                self.assertIn("Budget (Max Legacy / Min Guards)", out)
                self.assertIn("Status", out)
                self.assertIn("src/do_turn.cpp", out)
                self.assertIn("1 / 1", out)
                self.assertIn("src/activities/p1_craft.cpp", out)
                self.assertIn("0 / 0", out)
                self.assertIn(
                    "Totals: files=2, legacy_calls=1, headless_guards=1", out
                )
                self.assertIn("Global Modal Hooks: 5/5", out)

    def test_new_unbudgeted_activity_file_fails_cli_and_table(self) -> None:
        with tempfile.TemporaryDirectory(prefix="ccb_ui_act_") as tmp:
            base = Path(tmp)
            populate_all_global_hooks(base)
            write_fixture(
                base,
                "src/activities/p1_craft.cpp",
                "void act() {}\n",
            )
            write_budget(base)

            # A clean new activity file with 0 legacy calls stays passing.
            write_fixture(
                base,
                "src/activities/p9_clean.cpp",
                "void act_clean() {}\n",
            )
            clean_out = io.StringIO()
            with mock.patch.object(
                sys,
                "argv",
                ["check_ui_blocking.py", "--root", str(base), "--check"],
            ):
                with contextlib.redirect_stdout(clean_out):
                    rc_clean = check_ui_blocking.main()
            self.assertEqual(rc_clean, 0)
            self.assertIn("OK (unbudgeted)", clean_out.getvalue())

            # A new unbudgeted activity introducing a legacy UI call fails.
            write_fixture(
                base,
                "src/activities/p9_modal_leak.cpp",
                'void leak() { popup("blocked"); }\n',
            )
            stdout_buf = io.StringIO()
            stderr_buf = io.StringIO()
            with mock.patch.object(
                sys,
                "argv",
                ["check_ui_blocking.py", "--root", str(base), "--check"],
            ):
                with contextlib.redirect_stdout(stdout_buf):
                    with contextlib.redirect_stderr(stderr_buf):
                        rc = check_ui_blocking.main()
            self.assertEqual(rc, 1)
            out = stdout_buf.getvalue()
            err = stderr_buf.getvalue()
            self.assertIn("src/activities/p9_modal_leak.cpp", out)
            self.assertIn("- / -", out)
            self.assertIn("FAIL (unbudgeted)", out)
            self.assertIn("Global Modal Hooks: 5/5", out)
            self.assertIn("src/activities/p9_modal_leak.cpp", err)
            self.assertIn("unbudgeted", err)

    def test_table_marks_legacy_and_guard_budget_failures(self) -> None:
        with tempfile.TemporaryDirectory(prefix="ccb_ui_fail_") as tmp:
            base = Path(tmp)
            populate_all_global_hooks(base)
            write_fixture(
                base,
                "src/do_turn.cpp",
                '#include "core/ui_prompt_hook.h"\n'
                "void step() {\n"
                "    if (ccb::core::has_active_ui_prompt_hook()) { return; }\n"
                '    query_yn("ok");\n'
                "}\n",
            )
            write_budget(base)

            write_fixture(
                base,
                "src/do_turn.cpp",
                'void step() { query_yn("a"); query_yn("b"); }\n',
            )
            stdout_buf = io.StringIO()
            stderr_buf = io.StringIO()
            with mock.patch.object(
                sys,
                "argv",
                ["check_ui_blocking.py", "--root", str(base)],
            ):
                with contextlib.redirect_stdout(stdout_buf):
                    with contextlib.redirect_stderr(stderr_buf):
                        rc = check_ui_blocking.main()
            self.assertEqual(rc, 1)
            self.assertIn("FAIL (legacy,guards)", stdout_buf.getvalue())

    def test_write_budget_cli_contract(self) -> None:
        with tempfile.TemporaryDirectory(prefix="ccb_ui_wb_") as tmp:
            base = Path(tmp)
            populate_all_global_hooks(base)
            write_fixture(base, "src/do_turn.cpp", "void step() {}\n")
            stdout_buf = io.StringIO()
            with mock.patch.object(
                sys,
                "argv",
                [
                    "check_ui_blocking.py",
                    "--root",
                    str(base),
                    "--write-budget",
                ],
            ):
                with contextlib.redirect_stdout(stdout_buf):
                    rc = check_ui_blocking.main()
            self.assertEqual(rc, 0)
            self.assertTrue((base / "ai/ui-blocking-budget.json").is_file())
            out = stdout_buf.getvalue()
            self.assertIn("Global Modal Hooks: 5/5", out)
            self.assertIn("Wrote UI blocking budget to", out)

    def test_expanded_core_files_and_missing_optional_files(self) -> None:
        expected_new = (
            "src/iexamine.cpp",
            "src/faction_camp.cpp",
            "src/basecamp.cpp",
            "src/mission_companion.cpp",
            "src/construction.cpp",
            "src/clzones.cpp",
            "src/magic.cpp",
            "src/bionics.cpp",
            "src/monexamine.cpp",
            "src/avatar_action.cpp",
            "src/auto_pickup.cpp",
            "src/computer_session.cpp",
            "src/mp_gamestate.cpp",
            "src/mp_inventory_activity.cpp",
            "src/scripting/lua_platform/lua_platform_interaction.cpp",
            "src/scripting/lua_platform/lua_platform_runtime_dialogue.cpp",
        )
        for rel in expected_new:
            self.assertIn(rel, ROOT_CORE_FILES)

        with tempfile.TemporaryDirectory(prefix="ccb_ui_exp_") as tmp:
            base = Path(tmp)
            populate_all_global_hooks(base)
            # Only populate two expanded files; missing optional files are
            # ignored.
            write_fixture(
                base,
                "src/iexamine.cpp",
                '#include "core/ui_prompt_hook.h"\n'
                "void ex() {\n"
                '    if (ccb::core::try_headless_confirm_yn("e", "q")) { '
                'return; }\n'
                '    query_yn("q");\n'
                "}\n",
            )
            write_fixture(base, "src/magic.cpp", "void cast() {}\n")
            listed = list_core_files(base)
            self.assertEqual(listed, ["src/iexamine.cpp", "src/magic.cpp"])

            write_budget(base)
            report = check_repository(base)
            self.assertTrue(report.passed, msg=report.errors)

            # Regressing one of the expanded files fails.
            write_fixture(
                base,
                "src/magic.cpp",
                'void cast() { popup("boom"); }\n',
            )
            bad_report = check_repository(base)
            self.assertFalse(bad_report.passed)
            self.assertTrue(
                any("src/magic.cpp" in err for err in bad_report.errors)
            )

    def test_domains_rglob_and_unbudgeted_migration_rules(self) -> None:
        with tempfile.TemporaryDirectory(prefix="ccb_ui_dom_") as tmp:
            base = Path(tmp)
            populate_all_global_hooks(base)
            write_fixture(base, "src/do_turn.cpp", "void turn() {}\n")
            write_budget(base)

            # Unbudgeted nested domain file with guarded legacy calls passes.
            write_fixture(
                base,
                "src/domains/crafting/craft_ui.cpp",
                '#include "core/ui_prompt_hook.h"\n'
                "void craft_prompt() {\n"
                '    if (ccb::core::try_headless_confirm_yn("c", "q")) { '
                'return; }\n'
                '    query_yn("q");\n'
                "}\n",
            )
            write_fixture(
                base,
                "src/domains/top_level.cpp",
                "void top() {}\n",
            )
            write_fixture(
                base,
                "src/activities/p9_guarded.cpp",
                '#include "core/ui_prompt_hook.h"\n'
                "void act() {\n"
                "    if (ccb::core::has_active_ui_prompt_hook()) { return; }\n"
                '    popup("fallback");\n'
                "}\n",
            )
            listed = list_core_files(base)
            self.assertIn("src/domains/crafting/craft_ui.cpp", listed)
            self.assertIn("src/domains/top_level.cpp", listed)
            self.assertIn("src/activities/p9_guarded.cpp", listed)

            ok_report = check_repository(base)
            self.assertTrue(ok_report.passed, msg=ok_report.errors)

            # Unbudgeted domain file with legacy_calls > headless_guards fails.
            write_fixture(
                base,
                "src/domains/camp/unguarded.cpp",
                'void camp() { query_yn("a"); }\n',
            )
            bad_report = check_repository(base)
            self.assertFalse(bad_report.passed)
            self.assertTrue(
                any(
                    "src/domains/camp/unguarded.cpp" in err and
                    "legacy_calls" in err
                    for err in bad_report.errors
                )
            )

            # Once budgeted, max_legacy_calls / min_headless_guards are
            # enforced.
            write_budget(base)
            budgeted_ok = check_repository(base)
            self.assertTrue(budgeted_ok.passed, msg=budgeted_ok.errors)

            write_fixture(
                base,
                "src/domains/camp/unguarded.cpp",
                'void camp() { query_yn("a"); query_yn("b"); }\n',
            )
            budgeted_fail = check_repository(base)
            self.assertFalse(budgeted_fail.passed)
            self.assertTrue(
                any(
                    "src/domains/camp/unguarded.cpp" in err and
                    "exceeds budget" in err
                    for err in budgeted_fail.errors
                )
            )

    def test_zero_tolerance_mode_rejects_any_legacy_calls_or_guards(
        self,
    ) -> None:
        with tempfile.TemporaryDirectory(prefix="ccb_ui_zt_") as tmp:
            base = Path(tmp)
            populate_all_global_hooks(base)
            write_fixture(base, "src/do_turn.cpp", "void turn() {}\n")
            write_budget(base, zero_tolerance=True)

            ok_report = check_repository(base)
            self.assertTrue(ok_report.passed, msg=ok_report.errors)
            self.assertTrue(ok_report.zero_tolerance)

            # Even a guarded legacy call in unbudgeted domains/ fails
            # zero_tolerance.
            write_fixture(
                base,
                "src/domains/crafting/craft_ui.cpp",
                '#include "legacy_frontends/ui_prompt_hook.h"\n'
                "void craft_prompt() {\n"
                '    if (ccb::core::try_headless_confirm_yn("c", "q")) { '
                'return; }\n'
                '    query_yn("q");\n'
                "}\n",
            )
            guarded_fail = check_repository(base)
            self.assertFalse(guarded_fail.passed)
            self.assertTrue(
                any(
                    "src/domains/crafting/craft_ui.cpp" in err and
                    "zero_tolerance" in err
                    for err in guarded_fail.errors
                )
            )

            # Removing the domain leak restores pass; introducing only a guard
            # fails.
            (base / "src/domains/crafting/craft_ui.cpp").unlink()
            write_fixture(
                base,
                "src/do_turn.cpp",
                '#include "legacy_frontends/ui_prompt_hook.h"\n'
                "void turn() { ccb::core::has_active_ui_prompt_hook(); }\n",
            )
            guard_fail = check_repository(base)
            self.assertFalse(guard_fail.passed)
            self.assertTrue(
                any(
                    "src/do_turn.cpp" in err and "headless_guards" in err
                    for err in guard_fail.errors
                )
            )

            # Non-zero budget entry (e.g., max_legacy_calls: 1) also fails in
            # zero_tolerance.
            write_fixture(base, "src/do_turn.cpp", "void turn() {}\n")
            budget_file = base / "ai/ui-blocking-budget.json"
            budget_data = json.loads(budget_file.read_text(encoding="utf-8"))
            budget_data["files"]["src/do_turn.cpp"]["max_legacy_calls"] = 1
            budget_file.write_text(json.dumps(budget_data), encoding="utf-8")
            nonzero_budget_fail = check_repository(base)
            self.assertFalse(nonzero_budget_fail.passed)
            self.assertTrue(
                any(
                    "src/do_turn.cpp" in err and "zero_tolerance budget" in err
                    for err in nonzero_budget_fail.errors
                )
            )


if __name__ == "__main__":
    unittest.main()
