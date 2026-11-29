from __future__ import annotations

from pathlib import Path
import sys
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "agent"))

import check_rename_evasion as cre  # noqa: E402


def _make_patch(rel_path: str, old_lines: list[str], new_lines: list[str]) -> str:
    body = [
        f"diff --git a/{rel_path} b/{rel_path}",
        f"--- a/{rel_path}",
        f"+++ b/{rel_path}",
        f"@@ -1,{len(old_lines)} +1,{len(new_lines)} @@",
        *(f"-{ln}" for ln in old_lines),
        *(f"+{ln}" for ln in new_lines),
    ]
    return "\n".join(body) + "\n"


class RenameEvasionTests(unittest.TestCase):
    def test_detects_t1_and_u1_rename_evasion(self) -> None:
        old_t1 = [f"if( actor_{i}.is_avatar() ) {{}}" for i in range(25)]
        new_t1 = [f"if( actor_{i}.capabilities().requires_prompts ) {{}}" for i in range(20)] + [
            "void noop() {}" for _ in range(5)
        ]
        patch_t1 = _make_patch("src/domains/test.cpp", old_t1, new_t1)
        res_t1 = cre.analyze_rename_evasion(patch_t1)
        self.assertFalse(res_t1["passed"])
        self.assertGreaterEqual(res_t1["R1"], 1)
        self.assertTrue(
            any(v["replacement_identifier"] == "requires_prompts" for v in res_t1["violations"])
        )

        old_u1 = [f'query_yn("msg {i}");' for i in range(20)]
        new_u1 = [f'confirm_yn_or_headless("msg {i}");' for i in range(15)] + ["int x = 0;" for _ in range(5)]
        patch_u1 = _make_patch("src/iuse.cpp", old_u1, new_u1)
        res_u1 = cre.analyze_rename_evasion(patch_u1)
        self.assertFalse(res_u1["passed"])
        self.assertTrue(
            any(v["replacement_identifier"] == "confirm_yn_or_headless" for v in res_u1["violations"])
        )

    def test_allows_small_or_approved_or_non_rename_changes(self) -> None:
        # < 20 deletions does not trigger.
        patch_small = _make_patch(
            "src/domains/small.cpp",
            [f"is_avatar();" for _ in range(19)],
            [f"new_helper();" for _ in range(19)],
        )
        res_small = cre.analyze_rename_evasion(patch_small)
        self.assertTrue(res_small["passed"])
        self.assertEqual(res_small["R1"], 0)

        # >= 20 deletions WITHOUT a single >= 0.6N replacement identifier passes.
        old_clean = [f'popup("x");' for _ in range(20)]
        new_clean = [f"int choice_id_{i} = {i};" for i in range(20)]
        res_clean = cre.analyze_rename_evasion(_make_patch("src/domains/clean.cpp", old_clean, new_clean))
        self.assertTrue(res_clean["passed"])
        self.assertEqual(res_clean["R1"], 0)

        # Explicitly approved replacement in behavior-changes.md passes.
        with tempfile.TemporaryDirectory(prefix="ccb_r1_appr_") as tmp:
            bc = Path(tmp) / "behavior-changes.md"
            bc.write_text(
                "## Approved R1 Substitutions\n"
                "| ID | Replacement | Reason | Status |\n"
                "| --- | --- | --- | --- |\n"
                "| R1-1 | `WorldRuntime` | Pass explicit runtime | Approved |\n",
                encoding="utf-8",
            )
            approved = cre.load_approved_identifiers(bc)
            patch_appr = _make_patch(
                "src/domains/g1.cpp",
                ["get_map();" for _ in range(25)],
                ["WorldRuntime *rt;" for _ in range(20)],
            )
            res_appr = cre.analyze_rename_evasion(patch_appr, approved_identifiers=approved)
            self.assertTrue(res_appr["passed"])

    def test_detects_second_order_v21_rename_and_sim_file_deletion(self) -> None:
        old_t2 = [f"if( actor_{i}.is_monster_archetype() ) {{}}" for i in range(22)]
        new_t2 = [f"if( actor_{i}.has_monster_body() ) {{}}" for i in range(18)] + [
            "int ok = 0;" for _ in range(4)
        ]
        res_t2 = cre.analyze_rename_evasion(_make_patch("src/domains/t2.cpp", old_t2, new_t2))
        self.assertFalse(res_t2["passed"])
        self.assertTrue(
            any(v["replacement_identifier"] == "has_monster_body" for v in res_t2["violations"])
        )

        deleted_sim_patch = "\n".join([
            "diff --git a/src/domains/old_ui_caller.cpp b/src/domains/old_ui_caller.cpp",
            "deleted file mode 100644",
            "--- a/src/domains/old_ui_caller.cpp",
            "+++ /dev/null",
            "@@ -1,22 +0,0 @@",
            *[f'-query_yn("d{i}");' for i in range(22)],
            "diff --git a/src/legacy_frontends/moved_ui.cpp b/src/legacy_frontends/moved_ui.cpp",
            "new file mode 100644",
            "--- /dev/null",
            "+++ b/src/legacy_frontends/moved_ui.cpp",
            "@@ -0,0 +1,22 @@",
            *[f"+new_wrapper_{i}();" for i in range(22)],
            "diff --git a/src/domains/new_caller.cpp b/src/domains/new_caller.cpp",
            "new file mode 100644",
            "--- /dev/null",
            "+++ b/src/domains/new_caller.cpp",
            "@@ -0,0 +1,18 @@",
            *[f"+ask_user_sneaky();" for i in range(18)],
            "",
        ])
        res_del = cre.analyze_rename_evasion(deleted_sim_patch)
        self.assertFalse(res_del["passed"])
        self.assertTrue(
            any(v["replacement_identifier"] == "ask_user_sneaky" for v in res_del["violations"])
        )


if __name__ == "__main__":
    unittest.main()
