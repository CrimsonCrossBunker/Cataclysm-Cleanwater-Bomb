from __future__ import annotations

import copy
import io
import json
import os
import subprocess
import tempfile
import unittest
from contextlib import redirect_stderr, redirect_stdout
from pathlib import Path
from unittest import mock

from check_docs_impact import (
    changed_files,
    documentation_field_warnings,
    impacts,
    inventory_metadata_only_change,
    JSON_CONTRACT_INVENTORIES,
    load_rules,
    main,
    report,
    resolve_diff_base,
    validate_pr_body,
)


def complete_body(document_id: str = "architecture.lua-first-platform") -> str:
    return f"""#### Responsible human
@maintainer
#### Documentation impact
Refresh the Lua-first Platform contract reference after the source change.
#### Related CCB-Docs PR
https://github.com/CrimsonCrossBunker/CCB-Docs/pull/42
#### Affected documentation IDs
{document_id}
#### Generated reference impact
Regenerate and verify the checked-in Lua contract inventory.
"""


class DocsImpactTest(unittest.TestCase):
    def setUp(self) -> None:
        self.rules = [
            {
                "id": "governance",
                "enforcement": "advisory",
                "patterns": ["CONTRIBUTING.md"],
                "documentation_ids": ["contributing.overview"],
                "generated_reference_impact": False,
                "required_check_ids": [],
            },
            {
                "id": "lua",
                "enforcement": "required",
                "patterns": ["data/lua/*", "src/lua_platform_*"],
                "documentation_ids": ["architecture.lua-first-platform"],
                "generated_reference_impact": True,
                "required_check_ids": ["agent-context", "lua-contract"],
            },
        ]

    def test_matches_only_relevant_paths(self) -> None:
        result = impacts(
            [
                "src/game.cpp",
                "data/lua/types/ccb_platform_v1.d.lua",
            ],
            self.rules,
        )
        self.assertEqual(
            ["data/lua/types/ccb_platform_v1.d.lua"],
            result[0]["matched_files"],
        )
        self.assertEqual(result[0]["enforcement"], "required")

    def test_unrelated_path_has_no_impact(self) -> None:
        result = impacts(["src/game.cpp"], self.rules)
        self.assertEqual(result, [])
        self.assertEqual(validate_pr_body(complete_body(), result), [])

    def test_advisory_mapping_does_not_block_fields(self) -> None:
        result = impacts(["CONTRIBUTING.md"], self.rules)
        body = "#### Responsible human\n@maintainer\n"
        self.assertEqual(validate_pr_body(body, result), [])
        self.assertEqual(len(documentation_field_warnings(body, result)), 4)

    def test_required_mapping_blocks_missing_fields(self) -> None:
        result = impacts(["data/lua/types/ccb_platform_v1.d.lua"], self.rules)
        body = "#### Responsible human\n@maintainer\n"
        errors = validate_pr_body(body, result)
        self.assertEqual(len(errors), 4)
        self.assertTrue(
            all("missing required PR field" in error for error in errors)
        )
        self.assertEqual(documentation_field_warnings(body, result), [])

    def test_required_mapping_blocks_template_placeholders(self) -> None:
        result = impacts(["data/lua/types/ccb_platform_v1.d.lua"], self.rules)
        body = """#### Responsible human
@maintainer
#### Documentation impact
None
#### Related CCB-Docs PR
N/A
#### Affected documentation IDs
TBD
#### Generated reference impact
无
"""
        errors = validate_pr_body(body, result)
        self.assertEqual(len(errors), 4)
        self.assertTrue(all("placeholder" in error for error in errors))

    def test_required_mapping_accepts_complete_fields(self) -> None:
        result = impacts(["data/lua/types/ccb_platform_v1.d.lua"], self.rules)
        self.assertEqual(validate_pr_body(complete_body(), result), [])

    def test_required_mapping_rejects_wrong_docs_repository(self) -> None:
        result = impacts(["data/lua/types/ccb_platform_v1.d.lua"], self.rules)
        body = complete_body().replace(
            "CrimsonCrossBunker/CCB-Docs", "CrimsonCrossBunker/Other"
        )
        errors = validate_pr_body(body, result)
        self.assertTrue(any("CCB-Docs" in error for error in errors))

    def test_required_mapping_rejects_unmapped_document_id(self) -> None:
        result = impacts(["data/lua/types/ccb_platform_v1.d.lua"], self.rules)
        errors = validate_pr_body(complete_body("unrelated.page"), result)
        self.assertTrue(any("mapped ID" in error for error in errors))

    def test_each_required_mapping_needs_an_affected_id(self) -> None:
        rules = self.rules + [
            {
                "id": "json",
                "enforcement": "required",
                "patterns": ["tools/contracts.py"],
                "documentation_ids": ["json.overview"],
                "generated_reference_impact": True,
                "required_check_ids": ["json-contract"],
            }
        ]
        rules[1] = {**rules[1], "patterns": ["tools/contracts.py"]}
        result = impacts(["tools/contracts.py"], rules)
        errors = validate_pr_body(complete_body(), result)
        self.assertEqual(len(errors), 1)
        self.assertIn("json", errors[0])
        body = complete_body("architecture.lua-first-platform, json.overview")
        self.assertEqual(validate_pr_body(body, result), [])

    def test_responsible_human_cannot_be_placeholder_or_bot(self) -> None:
        self.assertTrue(
            validate_pr_body("#### Responsible human\n@username\n")
        )
        self.assertTrue(
            validate_pr_body("#### Responsible human\n@automation[bot]\n")
        )
        self.assertTrue(validate_pr_body("#### Responsible human\nNone\n"))

    def test_report_names_enforcement_and_checks(self) -> None:
        result = impacts(["data/lua/types/ccb_platform_v1.d.lua"], self.rules)
        output = report(result)
        self.assertIn("[required] lua", output)
        self.assertIn("agent-context, lua-contract", output)

    def test_staged_map_requires_entry_enforcement(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "docs-impact.yml"
            path.write_text(
                """schema_version: 1
kind: docs_impact
enforcement: staged
entries:
  - id: incomplete
    patterns: [README.md]
""",
                encoding="utf-8",
            )
            with self.assertRaisesRegex(
                ValueError, "must declare enforcement"
            ):
                load_rules(path)

    def test_ordinary_json_repository_rules_are_advisory(self) -> None:
        rules = load_rules()
        result = impacts(
            ["data/mods/TEST_DATA/modinfo.json", "src/savegame_json.cpp"],
            rules,
        )
        self.assertTrue(result)
        self.assertEqual(
            {item["enforcement"] for item in result}, {"advisory"}
        )

    def test_repository_rules_require_json_contract(self) -> None:
        result = impacts(
            ["tools/json_api/generate_contracts.py"], load_rules()
        )
        required = {
            item["id"] for item in result if item["enforcement"] == "required"
        }
        self.assertEqual(required, {"json-public-contract"})

    def test_changed_files_uses_merge_base_when_base_advances(self) -> None:
        def run_git(repo: Path, *args: str) -> None:
            subprocess.run(
                ["git", *args],
                cwd=repo,
                check=True,
                stdout=subprocess.PIPE,
                stderr=subprocess.PIPE,
                text=True,
            )

        with tempfile.TemporaryDirectory() as directory:
            repo = Path(directory)
            run_git(repo, "init", "-b", "main")
            run_git(repo, "config", "user.name", "Test User")
            run_git(repo, "config", "user.email", "test@example.com")
            (repo / "README.md").write_text("base\n", encoding="utf-8")
            run_git(repo, "add", "README.md")
            run_git(repo, "commit", "-m", "base")
            run_git(repo, "checkout", "-b", "feature")
            road = repo / "src/domains/worldgen/road.cpp"
            road.parent.mkdir(parents=True)
            road.write_text("// road change\n", encoding="utf-8")
            run_git(repo, "add", "src/domains/worldgen/road.cpp")
            run_git(repo, "commit", "-m", "feature")
            run_git(repo, "checkout", "main")
            lua_api = repo / "data/lua/types/ccb_platform_v1.d.lua"
            lua_api.parent.mkdir(parents=True)
            lua_api.write_text("-- contract\n", encoding="utf-8")
            run_git(repo, "add", "data/lua/types/ccb_platform_v1.d.lua")
            run_git(repo, "commit", "-m", "main advances")
            with mock.patch("check_docs_impact.ROOT", repo):
                self.assertEqual(
                    changed_files("main", "feature"),
                    ["src/domains/worldgen/road.cpp"],
                )

    def test_resolve_diff_base_falls_back_when_merge_base_unavailable(
        self,
    ) -> None:
        failed = subprocess.CompletedProcess(
            ["git", "merge-base", "base_sha", "head_sha"],
            128,
            stdout="",
            stderr="fatal: Not a valid object name base_sha\n",
        )
        with mock.patch(
            "check_docs_impact.subprocess.run", return_value=failed
        ):
            self.assertEqual(
                resolve_diff_base("base_sha", "head_sha"), "base_sha"
            )

    def test_internal_cpp_files_are_advisory_while_contracts_required(
        self,
    ) -> None:
        rules = load_rules()
        placeholder_body = """#### Responsible human
@maintainer
#### Documentation impact
None
#### Related CCB-Docs PR
None
#### Affected documentation IDs
None
#### Generated reference impact
None
"""
        internal_files = [
            "src/domains/game/init.cpp",
            "src/domains/items/item_factory_slots_misc.cpp",
            "src/domains/systems/generic_factory.h",
            "src/domains/systems/event.h",
            "src/scripting/lua_platform/loader/static_items_fields.cpp",
        ]
        for path in internal_files:
            with self.subTest(internal=path):
                result = impacts([path], rules)
                self.assertTrue(result)
                self.assertEqual(
                    {item["enforcement"] for item in result}, {"advisory"}
                )
                self.assertEqual(
                    validate_pr_body(placeholder_body, result), []
                )
        for path in (
            "data/lua/types/ccb_platform_v1.d.lua",
            "data/lua/reference/ccb_platform_api_v1.json",
            "tools/lua_api/generate_contracts.py",
        ):
            with self.subTest(lua_contract=path):
                result = impacts([path], rules)
                required = {
                    item["id"]
                    for item in result
                    if item["enforcement"] == "required"
                }
                self.assertEqual(required, {"lua-public-contract"})
        for path in (
            "data/reference/json/ccb_json_object_types.json",
            "tools/json_api/generate_contracts.py",
        ):
            with self.subTest(json_contract=path):
                result = impacts([path], rules)
                required = {
                    item["id"]
                    for item in result
                    if item["enforcement"] == "required"
                }
                self.assertEqual(required, {"json-public-contract"})


class InventoryMetadataImpactTest(unittest.TestCase):
    def setUp(self) -> None:
        self.path = "data/reference/json/ccb_json_object_types.json"
        self.before = {
            "source": {
                "source_fingerprint": "sha256:" + "a" * 64,
                "project": "CCB",
            },
            "entries": [
                {
                    "type": "MONSTER",
                    "instance_evidence": {
                        "occurrences": 2,
                        "examples": [
                            {
                                "path": "data/json/monsters.json",
                                "pointer": "/1",
                            }
                        ],
                    },
                    "documentation": {
                        "status": "not_found",
                        "evidence": [],
                        "confidence": "lexical_only",
                    },
                }
            ],
            "summary": {
                "tracked_json_files": 10,
                "top_level_objects": 40,
            },
        }
        self.after = copy.deepcopy(self.before)
        self.after["source"]["source_fingerprint"] = "sha256:" + "b" * 64

    def compare(self, after: object, path: str | None = None) -> bool:
        results = [
            subprocess.CompletedProcess([], 0, stdout=json.dumps(document))
            for document in (self.before, after)
        ]
        with mock.patch(
            "check_docs_impact.subprocess.run", side_effect=results
        ):
            return inventory_metadata_only_change(
                path or self.path, "base", "head"
            )

    def test_only_known_inventory_fingerprints_are_exempt(self) -> None:
        for path in sorted(JSON_CONTRACT_INVENTORIES):
            with self.subTest(path=path):
                self.assertTrue(self.compare(self.after, path))
        with mock.patch("check_docs_impact.subprocess.run") as git:
            self.assertFalse(
                inventory_metadata_only_change(
                    "src/domains/game/init.cpp", "base", "head"
                )
            )
            git.assert_not_called()

    def test_contract_changes_are_not_exempt(self) -> None:
        for field, value in (
            (
                "entries",
                [
                    {
                        "type": "ITEM",
                        "instance_evidence": {
                            "occurrences": 1,
                            "examples": [],
                        },
                    }
                ],
            ),
            ("summary", {"tracked_json_files": 99}),
            ("schema_version", 2),
        ):
            after = {**self.after, field: value}
            with self.subTest(field=field):
                self.assertFalse(self.compare(after))
        self.after["source"]["project"] = "Changed source contract"
        self.assertFalse(self.compare(self.after))

    def test_corpus_counter_refreshes_are_exempt(self) -> None:
        for field in (
            "tracked_json_files",
            "top_level_objects",
            "occurrences",
        ):
            after = copy.deepcopy(self.before)
            target = (
                after["entries"][0]["instance_evidence"]
                if field == "occurrences"
                else after["summary"]
            )
            target[field] += 1
            with self.subTest(field=field):
                self.assertTrue(self.compare(after))

    def test_instance_evidence_array_position_refreshes_are_exempt(
        self,
    ) -> None:
        after = copy.deepcopy(self.before)
        after["entries"][0]["instance_evidence"]["occurrences"] = 3
        after["entries"][0]["instance_evidence"]["examples"][0]["pointer"] = (
            "/42"
        )
        self.assertTrue(self.compare(after))
        after["entries"][0]["type"] = "ITEM"
        self.assertFalse(self.compare(after))

    def test_instance_evidence_changes_are_not_exempt(self) -> None:
        for reference in (
            {"path": "data/json/other.json", "pointer": "/1"},
            {"path": "data/json/../monsters.json", "pointer": "/1"},
            {"path": "src/monsters.json", "pointer": "/1"},
            {"path": "data/json/monsters.json", "pointer": "/~2"},
            {"path": "data/json/monsters.json", "pointer": 1},
            {"path": "data/json/monsters.json"},
            {
                "path": "data/json/monsters.json",
                "pointer": "/1",
                "extra": True,
            },
        ):
            after = copy.deepcopy(self.before)
            after["entries"][0]["instance_evidence"]["examples"] = [reference]
            with self.subTest(reference=reference):
                self.assertFalse(self.compare(after))

    def test_documentation_mutation_is_not_exempt(self) -> None:
        after = copy.deepcopy(self.before)
        after["entries"][0]["documentation"]["status"] = "lexically_mentioned"
        self.assertFalse(self.compare(after))

    def test_counter_schema_changes_are_not_exempt(self) -> None:
        for value in (None, -1, True, "41", 41.0):
            after = copy.deepcopy(self.before)
            after["summary"]["top_level_objects"] = value
            with self.subTest(value=value):
                self.assertFalse(self.compare(after))
        after = copy.deepcopy(self.before)
        del after["summary"]["top_level_objects"]
        self.assertFalse(self.compare(after))

    def test_missing_or_invalid_fingerprint_is_not_exempt(self) -> None:
        for value in (None, "invalid", 42):
            after = copy.deepcopy(self.after)
            after["source"]["source_fingerprint"] = value
            with self.subTest(fingerprint=value):
                self.assertFalse(self.compare(after))
        self.assertFalse(self.compare({"source": None}))
        self.assertFalse(self.compare([]))

    def test_unreadable_or_invalid_inventory_is_not_exempt(self) -> None:
        with mock.patch(
            "check_docs_impact.subprocess.run",
            side_effect=subprocess.CalledProcessError(128, ["git", "show"]),
        ):
            self.assertFalse(
                inventory_metadata_only_change(self.path, "base", "head")
            )
        with mock.patch(
            "check_docs_impact.subprocess.run",
            return_value=subprocess.CompletedProcess([], 0, stdout="invalid"),
        ):
            self.assertFalse(
                inventory_metadata_only_change(self.path, "base", "head")
            )

    def cli_result(self, files: list[str], revisions: bool = True) -> int:
        argv = ["check_docs_impact.py", "--check-pr-body"]
        if revisions:
            argv.extend(["--base", "base", "--head", "head"])
        else:
            for path in files:
                argv.extend(["--changed-file", path])
        with (
            mock.patch("sys.argv", argv),
            mock.patch("check_docs_impact.changed_files", return_value=files),
            mock.patch(
                "check_docs_impact.inventory_metadata_only_change",
                side_effect=lambda path, base, head: path == self.path,
            ),
            mock.patch.dict(
                os.environ,
                {
                    "PR_BODY": "#### Responsible human\n@maintainer\n",
                    "GITHUB_STEP_SUMMARY": "",
                },
            ),
            redirect_stdout(io.StringIO()),
            redirect_stderr(io.StringIO()),
        ):
            return main()

    def test_refresh_does_not_hide_a_source_contract_change(self) -> None:
        self.assertEqual(self.cli_result([self.path]), 0)
        self.assertEqual(
            self.cli_result(
                [self.path, "tools/json_api/generate_contracts.py"]
            ),
            1,
        )

    def test_without_revision_evidence_inventory_stays_required(self) -> None:
        self.assertEqual(self.cli_result([self.path], revisions=False), 1)


if __name__ == "__main__":
    unittest.main()
