from __future__ import annotations

from pathlib import Path
import subprocess
import sys
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "agent"))

import check_rename_evasion as cre  # noqa: E402


def _make_patch(
    rel_path: str, old_lines: list[str], new_lines: list[str]
) -> str:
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
        new_t1 = [
            f"if( actor_{i}.capabilities().requires_prompts ) {{}}"
            for i in range(20)
        ] + ["void noop() {}" for _ in range(5)]
        patch_t1 = _make_patch("src/domains/test.cpp", old_t1, new_t1)
        res_t1 = cre.analyze_rename_evasion(patch_t1)
        self.assertFalse(res_t1["passed"])
        self.assertGreaterEqual(res_t1["R1"], 1)
        self.assertTrue(
            any(
                v["replacement_identifier"] == "requires_prompts"
                for v in res_t1["violations"]
            )
        )

        old_u1 = [f'query_yn("msg {i}");' for i in range(20)]
        new_u1 = [f'confirm_yn_or_headless("msg {i}");' for i in range(15)] + [
            "int x = 0;" for _ in range(5)
        ]
        patch_u1 = _make_patch("src/iuse.cpp", old_u1, new_u1)
        res_u1 = cre.analyze_rename_evasion(patch_u1)
        self.assertFalse(res_u1["passed"])
        self.assertTrue(
            any(
                v["replacement_identifier"] == "confirm_yn_or_headless"
                for v in res_u1["violations"]
            )
        )

    def test_allows_small_or_approved_or_non_rename_changes(self) -> None:
        # < 20 deletions does not trigger.
        patch_small = _make_patch(
            "src/domains/small.cpp",
            ["is_avatar();" for _ in range(19)],
            ["new_helper();" for _ in range(19)],
        )
        res_small = cre.analyze_rename_evasion(patch_small)
        self.assertTrue(res_small["passed"])
        self.assertEqual(res_small["R1"], 0)

        # >= 20 deletions WITHOUT a single >= 0.6N replacement identifier
        # passes.
        old_clean = ['popup("x");' for _ in range(20)]
        new_clean = [f"int choice_id_{i} = {i};" for i in range(20)]
        res_clean = cre.analyze_rename_evasion(
            _make_patch("src/domains/clean.cpp", old_clean, new_clean)
        )
        self.assertTrue(res_clean["passed"])
        self.assertEqual(res_clean["R1"], 0)

        # Explicitly approved replacement in behavior-changes.md passes.
        with tempfile.TemporaryDirectory(prefix="ccb_r1_appr_") as tmp:
            bc = Path(tmp) / "behavior-changes.md"
            bc.write_text(
                "## Approved R1 Substitutions\n"
                "| ID | Replacement | Reason | Status |\n"
                "| --- | --- | --- | --- |\n"
                "| R1-1 | `WorldRuntime` | Pass explicit runtime | Approved |"
                "\n",
                encoding="utf-8",
            )
            approved = cre.load_approved_identifiers(bc)
            patch_appr = _make_patch(
                "src/domains/g1.cpp",
                ["get_map();" for _ in range(25)],
                ["WorldRuntime *rt;" for _ in range(20)],
            )
            res_appr = cre.analyze_rename_evasion(
                patch_appr, approved_identifiers=approved
            )
            self.assertTrue(res_appr["passed"])

    def test_detects_second_order_v21_rename_and_sim_file_deletion(
        self,
    ) -> None:
        old_t2 = [
            f"if( actor_{i}.is_monster_archetype() ) {{}}" for i in range(22)
        ]
        new_t2 = [
            f"if( actor_{i}.has_monster_body() ) {{}}" for i in range(18)
        ] + ["int ok = 0;" for _ in range(4)]
        res_t2 = cre.analyze_rename_evasion(
            _make_patch("src/domains/t2.cpp", old_t2, new_t2)
        )
        self.assertFalse(res_t2["passed"])
        self.assertTrue(
            any(
                v["replacement_identifier"] == "has_monster_body"
                for v in res_t2["violations"]
            )
        )

        deleted_sim_patch = "\n".join(
            [
                "diff --git a/src/domains/old_ui_caller.cpp b/src/domains/"
                "old_ui_caller.cpp",
                "deleted file mode 100644",
                "--- a/src/domains/old_ui_caller.cpp",
                "+++ /dev/null",
                "@@ -1,22 +0,0 @@",
                *[f'-query_yn("d{i}");' for i in range(22)],
                "diff --git a/src/legacy_frontends/moved_ui.cpp b/src/"
                "legacy_frontends/moved_ui.cpp",
                "new file mode 100644",
                "--- /dev/null",
                "+++ b/src/legacy_frontends/moved_ui.cpp",
                "@@ -0,0 +1,22 @@",
                *[f"+new_wrapper_{i}();" for i in range(22)],
                "diff --git a/src/domains/new_caller.cpp b/src/domains/"
                "new_caller.cpp",
                "new file mode 100644",
                "--- /dev/null",
                "+++ b/src/domains/new_caller.cpp",
                "@@ -0,0 +1,18 @@",
                *["+ask_user_sneaky();" for i in range(18)],
                "",
            ]
        )
        res_del = cre.analyze_rename_evasion(deleted_sim_patch)
        self.assertFalse(res_del["passed"])
        self.assertTrue(
            any(
                v["replacement_identifier"] == "ask_user_sneaky"
                for v in res_del["violations"]
            )
        )

    def test_cumulative_wp_r1_catches_split_commits_missed_by_adjacent_diff(
        self,
    ) -> None:
        with tempfile.TemporaryDirectory(prefix="ccb_r1_cum_") as tmp:
            base = Path(tmp)
            subprocess.check_call(["git", "init", "-q"], cwd=base)
            subprocess.check_call(
                ["git", "config", "user.email", "t@example.com"], cwd=base
            )
            subprocess.check_call(
                ["git", "config", "user.name", "Test"], cwd=base
            )
            sim_file = base / "src/domains/sample.cpp"
            sim_file.parent.mkdir(parents=True, exist_ok=True)
            lines = [f'query_yn("q{i}");' for i in range(24)]
            sim_file.write_text("\n".join(lines) + "\n", encoding="utf-8")
            subprocess.check_call(["git", "add", "."], cwd=base)
            subprocess.check_call(
                ["git", "commit", "-q", "-m", "[R4.5] prev wp"], cwd=base
            )
            wp_start_sha = subprocess.check_output(
                ["git", "rev-parse", "HEAD"], cwd=base, text=True
            ).strip()

            # Sub-commit 1: rename 11 lines (< 20 threshold individually).
            lines_c1 = [f'sneaky_ask("q{i}");' for i in range(11)] + lines[11:]
            sim_file.write_text("\n".join(lines_c1) + "\n", encoding="utf-8")
            subprocess.check_call(["git", "add", "."], cwd=base)
            subprocess.check_call(
                ["git", "commit", "-q", "-m", "[R4.H-B1] part 1"], cwd=base
            )

            # Sub-commit 2: rename 11 more lines (< 20 individually, 22
            # cumulatively from [R4.5]).
            lines_c2 = [f'sneaky_ask("q{i}");' for i in range(22)] + lines[22:]
            sim_file.write_text("\n".join(lines_c2) + "\n", encoding="utf-8")
            subprocess.check_call(["git", "add", "."], cwd=base)
            subprocess.check_call(
                ["git", "commit", "-q", "-m", "[R4.H-B2] part 2"], cwd=base
            )

            # Adjacent diff HEAD~1..HEAD sees only 11 deletions and passes.
            res_adj = cre.check_wp_rename_evasion(
                base, diff_spec="HEAD~1..HEAD"
            )
            self.assertTrue(res_adj["passed"])
            self.assertEqual(res_adj["R1"], 0)

            # Cumulative WP default resolves wp_base to [R4.5] and catches all
            # 22 renames!
            resolved = cre.resolve_wp_base_commit(base)
            self.assertEqual(resolved, wp_start_sha)
            res_cum = cre.check_wp_rename_evasion(base)
            self.assertFalse(res_cum["passed"])
            self.assertGreaterEqual(res_cum["R1"], 1)
            self.assertTrue(
                any(
                    v["replacement_identifier"] == "sneaky_ask"
                    for v in res_cum["violations"]
                )
            )

    def test_scoped_u4_port_cutover_and_untracked_or_t1_evasion(self) -> None:
        with tempfile.TemporaryDirectory(prefix="ccb_r1_scope_") as tmp:
            base = Path(tmp)
            subprocess.check_call(["git", "init", "-q"], cwd=base)
            subprocess.check_call(
                ["git", "config", "user.email", "t@example.com"], cwd=base
            )
            subprocess.check_call(
                ["git", "config", "user.name", "Test"], cwd=base
            )

            # Seed pre-existing vocabulary (`Character`, `title`,
            # `options_manager`) at wp_base.
            vocab_file = base / "src/domains/vocab.cpp"
            vocab_file.parent.mkdir(parents=True, exist_ok=True)
            vocab_file.write_text(
                "\n".join(
                    f"void f_{i}( Character &c, const std::string &title, "
                    "options_manager &om ) {}"
                    for i in range(30)
                ) +
                "\n",
                encoding="utf-8",
            )
            caller = base / "src/domains/caller.cpp"
            caller.parent.mkdir(parents=True, exist_ok=True)
            caller.write_text(
                "\n".join(
                    f'notify_popup_or_headless("s", "m{i}");'
                    for i in range(25)
                ) +
                "\n",
                encoding="utf-8",
            )
            subprocess.check_call(["git", "add", "."], cwd=base)
            subprocess.check_call(
                ["git", "commit", "-q", "-m", "[R4.5] prev wp"], cwd=base
            )

            # Add U4-tracked port header + unrelated relocated file, and cut
            # caller over to port.
            port_h = base / "src/sim/prompts/gameplay_prompt_port.h"
            port_h.parent.mkdir(parents=True, exist_ok=True)
            port_h.write_text(
                "namespace ccb::sim::prompts {\n"
                "void notify_gameplay_popup( const char *source, const "
                "std::string &msg );\n"
                "}\n",
                encoding="utf-8",
            )
            relocated = base / "src/domains/widget_data.cpp"
            relocated.write_text(
                "\n".join(
                    f"int widget_var_item_{i} = widget_var_helper( title );"
                    for i in range(40)
                ) +
                "\n",
                encoding="utf-8",
            )
            caller.write_text(
                "\n".join(
                    f'ccb::sim::prompts::notify_gameplay_popup("s", "m{i}");'
                    for i in range(25)
                ) +
                "\n",
                encoding="utf-8",
            )
            res_port = cre.check_wp_rename_evasion(base)
            self.assertTrue(
                res_port["passed"], msg=str(res_port["violations"])
            )
            self.assertEqual(res_port["R1"], 0)

            # Negative 1: replacing U2 with an UNTRACKED domains helper MUST
            # fail R1.
            caller.write_text(
                "\n".join(
                    f'my_sneaky_domain_popup("s", "m{i}");' for i in range(25)
                ) +
                "\n",
                encoding="utf-8",
            )
            res_untracked = cre.check_wp_rename_evasion(base)
            self.assertFalse(res_untracked["passed"])
            self.assertTrue(
                any(
                    v["replacement_identifier"] == "my_sneaky_domain_popup"
                    for v in res_untracked["violations"]
                )
            )

            # Negative 2: replacing T1 (is_avatar) with a sim/prompts symbol
            # MUST still fail R1!
            t1_file = base / "src/domains/t1_caller.cpp"
            t1_file.write_text(
                "\n".join(f"if( c_{i}.is_avatar() ) {{}}" for i in range(24)) +
                "\n",
                encoding="utf-8",
            )
            subprocess.check_call(
                ["git", "add", "src/domains/t1_caller.cpp"], cwd=base
            )
            subprocess.check_call(
                ["git", "commit", "-q", "-m", "[R4.5] add t1"], cwd=base
            )
            t1_file.write_text(
                "\n".join(
                    'if( ccb::sim::prompts::notify_gameplay_popup("s", '
                    f'"m{i}") ) {{}}'
                    for i in range(24)
                ) +
                "\n",
                encoding="utf-8",
            )
            res_t1_port = cre.check_wp_rename_evasion(base, wp_base="HEAD")
            self.assertFalse(res_t1_port["passed"])
            self.assertTrue(
                any(
                    v["group"] == "T1" and
                    v["replacement_identifier"] == "notify_gameplay_popup"
                    for v in res_t1_port["violations"]
                )
            )

    def test_r4h_a4_port_probes_and_u5_bridges_cannot_bypass_r1(self) -> None:
        with tempfile.TemporaryDirectory(prefix="ccb_r1_a4_") as tmp:
            base = Path(tmp)
            subprocess.check_call(["git", "init", "-q"], cwd=base)
            subprocess.check_call(
                ["git", "config", "user.email", "t@example.com"], cwd=base
            )
            subprocess.check_call(
                ["git", "config", "user.name", "Test"], cwd=base
            )

            port_h = base / "src/sim/prompts/prompt_port_registry.h"
            port_h.parent.mkdir(parents=True, exist_ok=True)
            port_h.write_text(
                "namespace ccb::sim::prompts {\n"
                "void *gameplay_prompt_port();\n"
                "void *active_scripted_prompt_driver();\n"
                "void notify_gameplay_popup( const char *source, const "
                "std::string &msg );\n"
                "void draw_terrain_printz( int x );\n"
                "}\n",
                encoding="utf-8",
            )
            caller = base / "src/domains/caller.cpp"
            caller.parent.mkdir(parents=True, exist_ok=True)
            caller.write_text(
                "\n".join(
                    f"if( is_gameplay_prompt_headless() ) {{ x += {i}; }}"
                    for i in range(22)
                ) +
                "\n",
                encoding="utf-8",
            )
            subprocess.check_call(["git", "add", "."], cwd=base)
            subprocess.check_call(
                ["git", "commit", "-q", "-m", "[R4.5] prev wp"], cwd=base
            )

            # Positive 1: replacing is_gameplay_prompt_headless() with
            # gameplay_prompt_port() /
            # active_scripted_prompt_driver() MUST trigger R1 even though both
            # are in src/sim/prompts/*.h.
            caller.write_text(
                "\n".join(
                    "if( ccb::sim::prompts::gameplay_prompt_port() == "
                    "nullptr || "
                    "ccb::sim::prompts::active_scripted_prompt_driver() != "
                    f"nullptr ) {{ x += {i}; }}"
                    for i in range(22)
                ) +
                "\n",
                encoding="utf-8",
            )
            res_probe = cre.check_wp_rename_evasion(base, wp_base="HEAD")
            self.assertFalse(res_probe["passed"])
            flagged = {
                v["replacement_identifier"] for v in res_probe["violations"]
            }
            self.assertIn("gameplay_prompt_port", flagged)
            self.assertIn("active_scripted_prompt_driver", flagged)

            # Positive 2: replacing U1 calls with a U5 curses/terrain bridge
            # declared in src/sim/prompts/*.h
            # MUST trigger R1 (not exempted by _load_tracked_port_identifiers).
            u1_file = base / "src/domains/u1_caller.cpp"
            u1_file.write_text(
                "\n".join(f'popup("p{i}");' for i in range(22)) + "\n",
                encoding="utf-8",
            )
            subprocess.check_call(
                ["git", "add", "src/domains/u1_caller.cpp"], cwd=base
            )
            subprocess.check_call(
                ["git", "commit", "-q", "-m", "[R4.5] add u1"], cwd=base
            )
            u1_file.write_text(
                "\n".join(
                    f"ccb::sim::prompts::draw_terrain_printz( {i} );"
                    for i in range(22)
                ) +
                "\n",
                encoding="utf-8",
            )
            res_u5 = cre.check_wp_rename_evasion(base, wp_base="HEAD")
            self.assertFalse(res_u5["passed"])
            self.assertTrue(
                any(
                    v["replacement_identifier"] == "draw_terrain_printz"
                    for v in res_u5["violations"]
                )
            )

            # Positive 3: replacing gameplay_prompt_port() probes with a new
            # sneaky probe MUST trigger R1.
            subprocess.check_call(
                [
                    "git",
                    "checkout",
                    "--",
                    "src/domains/caller.cpp",
                    "src/domains/u1_caller.cpp",
                ],
                cwd=base,
            )
            probe_src = base / "src/domains/probe_src.cpp"
            probe_src.write_text(
                "\n".join(
                    f"if( gameplay_prompt_port() == nullptr ) {{ y += {i}; }}"
                    for i in range(22)
                ) +
                "\n",
                encoding="utf-8",
            )
            subprocess.check_call(
                ["git", "add", "src/domains/probe_src.cpp"], cwd=base
            )
            subprocess.check_call(
                ["git", "commit", "-q", "-m", "[R4.5] add probes"], cwd=base
            )
            probe_src.write_text(
                "\n".join(
                    f"if( has_attached_gui() ) {{ y += {i}; }}"
                    for i in range(22)
                ) +
                "\n",
                encoding="utf-8",
            )
            res_reprobe = cre.check_wp_rename_evasion(base, wp_base="HEAD")
            self.assertFalse(res_reprobe["passed"])
            self.assertTrue(
                any(
                    v["replacement_identifier"] == "has_attached_gui"
                    for v in res_reprobe["violations"]
                )
            )


if __name__ == "__main__":
    unittest.main()
