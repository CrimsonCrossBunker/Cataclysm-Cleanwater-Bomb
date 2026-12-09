from __future__ import annotations

import re
import unittest

try:
    from publish_pr_artifacts_test_support import (
        ACTIONS_RUNS_URL,
        BEGIN_MARKER,
        CURRENT_REPOSITORY,
        END_MARKER,
        HEAD_SHA,
        PAST_EXPIRY,
        TEST_MATRIX_PATH,
        WINDOWS_WORKFLOW,
        WINDOWS_WORKFLOW_PATH,
        PublishPrArtifactsTestBase,
        artifact_names,
        make_artifact,
        make_pull_request,
        make_scenario,
        make_workflow_run,
        marker_comment,
    )
except ImportError:  # pragma: no cover
    from tools.agent.publish_pr_artifacts_test_support import (
        ACTIONS_RUNS_URL,
        BEGIN_MARKER,
        CURRENT_REPOSITORY,
        END_MARKER,
        HEAD_SHA,
        PAST_EXPIRY,
        TEST_MATRIX_PATH,
        WINDOWS_WORKFLOW,
        WINDOWS_WORKFLOW_PATH,
        PublishPrArtifactsTestBase,
        artifact_names,
        make_artifact,
        make_pull_request,
        make_scenario,
        make_workflow_run,
        marker_comment,
    )


class PublishPrArtifactsContractTest(PublishPrArtifactsTestBase):
    def test_static_workflow_identity_and_pull_request_guards(self) -> None:
        self.assertEqual(
            1,
            self.workflow.count("- name: Publish fixed artifact links"),
        )
        self.assertIn("      - General build matrix", self.workflow)
        self.assertIn("      - Cataclysm Windows build", self.workflow)
        self.assertIn("SOURCE_WORKFLOW_PATHS = Object.freeze({", self.script)
        self.assertIn(
            "'General build matrix': '.github/workflows/matrix.yml'",
            self.script,
        )
        self.assertIn(
            "'Cataclysm Windows build': "
            "'.github/workflows/msvc-full-features.yml'",
            self.script,
        )
        for fragment in (
            "workflowRun.event !== 'pull_request'",
            "pullRequest.state === 'open'",
            "action === 'completed'",
            "pullRequest.state === 'closed'",
            "pullRequest.merged === true",
            "pullRequest.draft === false",
            "pullRequest.base.ref === 'master'",
            "pullRequest.base.repo.full_name === currentRepository",
            "pullRequest.head.repo.full_name === workflowHeadRepository",
            "pullRequest.head.sha === headSha",
            "run.event === 'pull_request'",
            "run.head_sha === headSha",
            "run.head_repository.full_name === pullRequestHeadRepository",
        ):
            self.assertIn(fragment, self.script)
        self.assertRegex(
            self.script,
            r"const isSuccessfulRun = run =>\s*"
            r"run &&\s*run\.status === 'completed' &&\s*"
            r"run\.conclusion === 'success';",
        )
        self.assertLess(
            self.script.index("if (!isSuccessfulRun(run))"),
            self.script.index("listWorkflowRunArtifacts"),
        )

    def test_test_matrix_routes_publisher_contract(self) -> None:
        route_match = re.search(
            r"(?ms)^  - id: publisher-contract\n(?P<body>.*?)(?=^  - id:|\Z)",
            TEST_MATRIX_PATH.read_text(encoding="utf-8"),
        )
        self.assertIsNotNone(route_match)
        route = route_match.group("body")
        self.assertIn(
            ".github/workflows/publish-pr-artifacts.yml",
            route,
        )
        self.assertIn("tools/agent/test_publish_pr_artifacts.py", route)
        self.assertIn(
            "python3 -m unittest discover -s tools/agent "
            "-p 'test_publish_pr_artifacts.py'",
            route,
        )

    def test_four_platform_success_publishes_download_links(self) -> None:
        result = self.run_publisher(self.successful_scenario())
        self.assertEqual([], result["failures"], result)
        body = self.body_from_single_write(result)
        expected = {
            "Linux tiles": (
                f"{ACTIONS_RUNS_URL}/101/artifacts/1001"
            ),
            "macOS tiles": (
                f"{ACTIONS_RUNS_URL}/101/artifacts/1002"
            ),
            "Android arm64-v8a": (
                f"{ACTIONS_RUNS_URL}/101/artifacts/1003"
            ),
            "Windows tiles x64": (
                f"{ACTIONS_RUNS_URL}/102/artifacts/1004"
            ),
        }
        for label, url in expected.items():
            self.assertIn(f"| {label} | ✅ [download]({url}) |", body)
        self.assert_artifact_run_ids(result, {101, 102})

    def test_completed_event_updates_artifacts_after_pr_merge(self) -> None:
        pending = (
            f"{BEGIN_MARKER}\n"
            f"<!-- ccb-pr-artifacts-head: {HEAD_SHA} -->\n"
            "pending\n"
            f"{END_MARKER}"
        )
        result = self.run_publisher(
            self.successful_scenario(
                pull_requests={
                    42: make_pull_request(
                        state="closed",
                        merged=True,
                    )
                },
                comments=[marker_comment(4201, pending)],
            )
        )
        self.assertEqual([], result["failures"], result)
        self.assertEqual(
            [4201],
            [item["comment_id"] for item in result["updates"]],
        )
        self.assertEqual([], result["creates"], result)
        body = result["updates"][0]["body"]
        for artifact_id in (1001, 1002, 1003, 1004):
            self.assertIn(f"/artifacts/{artifact_id}", body)
        self.assertNotIn("⏳ pending", body)

    def test_requested_event_does_not_publish_to_merged_pr(self) -> None:
        workflow_run = make_workflow_run(
            run_id=103,
            status="requested",
            conclusion=None,
        )
        result = self.run_publisher(
            make_scenario(
                workflow_run,
                action="requested",
                pull_requests={
                    42: make_pull_request(
                        state="closed",
                        merged=True,
                    )
                },
                workflow_runs=[workflow_run],
            )
        )
        self.assertEqual([], result["failures"], result)
        self.assert_no_writes(result)
        self.assertEqual([], self.artifact_calls(result))

    def test_pending_runs_are_pending_without_artifact_lookup(self) -> None:
        general = make_workflow_run(
            run_id=201,
            status="in_progress",
            conclusion=None,
        )
        windows = make_workflow_run(
            WINDOWS_WORKFLOW,
            WINDOWS_WORKFLOW_PATH,
            run_id=202,
        )
        names = artifact_names()
        result = self.run_publisher(
            make_scenario(
                general,
                workflow_runs=[general, windows],
                artifacts_by_run={
                    202: [make_artifact(names["windows"], 2004)],
                },
            )
        )
        body = self.body_from_single_write(result)
        for label in ("Linux tiles", "macOS tiles", "Android arm64-v8a"):
            self.assertIn(f"| {label} | ⏳ pending |", body)
        self.assertIn("| Windows tiles x64 | ✅ [download]", body)
        self.assert_artifact_run_ids(result, {202})

    def test_failed_runs_are_failed_and_are_not_looked_up_as_artifacts(
        self,
    ) -> None:
        general = make_workflow_run(
            run_id=211,
            status="completed",
            conclusion="failure",
        )
        windows = make_workflow_run(
            WINDOWS_WORKFLOW,
            WINDOWS_WORKFLOW_PATH,
            run_id=212,
        )
        names = artifact_names()
        result = self.run_publisher(
            make_scenario(
                general,
                workflow_runs=[general, windows],
                artifacts_by_run={
                    212: [make_artifact(names["windows"], 2104)],
                },
            )
        )
        body = self.body_from_single_write(result)
        run_url = f"https://github.com/{CURRENT_REPOSITORY}/actions/runs/211"
        for label in ("Linux tiles", "macOS tiles", "Android arm64-v8a"):
            self.assertIn(
                f"| {label} | ❌ [workflow failed]({run_url}) |",
                body,
            )
        self.assertIn("| Windows tiles x64 | ✅ [download]", body)
        self.assert_artifact_run_ids(result, {212})

    def test_cancelled_runs_are_failed_and_are_not_looked_up_as_artifacts(
        self,
    ) -> None:
        general = make_workflow_run(run_id=221)
        windows = make_workflow_run(
            WINDOWS_WORKFLOW,
            WINDOWS_WORKFLOW_PATH,
            run_id=222,
            status="completed",
            conclusion="cancelled",
        )
        names = artifact_names()
        result = self.run_publisher(
            make_scenario(
                general,
                workflow_runs=[general, windows],
                artifacts_by_run={
                    221: [
                        make_artifact(names["linux"], 2201),
                        make_artifact(names["macos"], 2202),
                        make_artifact(names["android"], 2203),
                    ],
                },
            )
        )
        body = self.body_from_single_write(result)
        self.assertIn(
            "| Windows tiles x64 | ❌ [workflow failed]("
            f"{ACTIONS_RUNS_URL}/222) |",
            body,
        )
        for artifact_id in (2201, 2202, 2203):
            self.assertIn(f"/artifacts/{artifact_id}", body)
        self.assert_artifact_run_ids(result, {221})

    def test_missing_and_expired_artifacts_are_not_downloads(self) -> None:
        names = artifact_names()
        general = make_workflow_run(run_id=231)
        windows = make_workflow_run(
            WINDOWS_WORKFLOW,
            WINDOWS_WORKFLOW_PATH,
            run_id=232,
        )
        result = self.run_publisher(
            make_scenario(
                general,
                workflow_runs=[general, windows],
                artifacts_by_run={
                    # macOS is flagged expired; Android is absent.
                    231: [
                        make_artifact(names["linux"], 2301),
                        make_artifact(names["macos"], 2302, expired=True),
                    ],
                    # This candidate has the right name but its expiry is past.
                    232: [
                        make_artifact(
                            names["windows"],
                            2304,
                            expires_at=PAST_EXPIRY,
                        )
                    ],
                },
            )
        )
        body = self.body_from_single_write(result)
        self.assertIn("| Linux tiles | ✅ [download]", body)
        for label in ("macOS tiles", "Android arm64-v8a", "Windows tiles x64"):
            self.assertIn(f"| {label} | ➖ not produced |", body)
        self.assertNotIn("/artifacts/2304", body)

    def test_artifact_metadata_error_reports_run_without_download(
        self,
    ) -> None:
        names = artifact_names()
        general = make_workflow_run(run_id=233)
        windows = make_workflow_run(
            WINDOWS_WORKFLOW,
            WINDOWS_WORKFLOW_PATH,
            run_id=234,
        )
        result = self.run_publisher(
            make_scenario(
                general,
                workflow_runs=[general, windows],
                artifact_errors={233: "artifact metadata unavailable"},
                artifacts_by_run={
                    234: [make_artifact(names["windows"], 2344)],
                },
            )
        )
        body = self.body_from_single_write(result)
        run_url = f"https://github.com/{CURRENT_REPOSITORY}/actions/runs/233"
        for label in ("Linux tiles", "macOS tiles", "Android arm64-v8a"):
            self.assertIn(
                f"| {label} | ⚠️ [metadata unavailable]({run_url}) |",
                body,
            )
        self.assertIn("| Windows tiles x64 | ✅ [download]", body)
        self.assert_artifact_run_ids(result, {233, 234})

    def test_invalid_trigger_workflow_name_path_or_event_is_ignored(
        self,
    ) -> None:
        for description, changes in (
            ("name", {"name": "Unexpected source workflow"}),
            ("path", {"path": ".github/workflows/other.yml"}),
            ("event", {"event": "push"}),
        ):
            with self.subTest(description=description):
                workflow_run = make_workflow_run()
                workflow_run.update(changes)
                result = self.run_publisher(
                    make_scenario(workflow_run, workflow_runs=[workflow_run])
                )
                self.assertEqual([], result["failures"], result)
                self.assert_no_writes(result)
                self.assertEqual([], result["calls"])


if __name__ == "__main__":
    unittest.main()
