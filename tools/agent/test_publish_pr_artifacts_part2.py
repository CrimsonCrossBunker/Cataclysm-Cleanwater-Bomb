from __future__ import annotations

import copy
import unittest
from typing import Any

try:
    from publish_pr_artifacts_test_support import (
        BEGIN_MARKER,
        CURRENT_REPOSITORY,
        END_MARKER,
        GENERAL_WORKFLOW_PATH,
        HEAD_REPOSITORY,
        HEAD_SHA,
        OTHER_SHA,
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
        BEGIN_MARKER,
        CURRENT_REPOSITORY,
        END_MARKER,
        GENERAL_WORKFLOW_PATH,
        HEAD_REPOSITORY,
        HEAD_SHA,
        OTHER_SHA,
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


class PublishPrArtifactsEdgeCaseTest(PublishPrArtifactsTestBase):
    def test_invalid_sha_is_failed_before_pull_request_lookup(self) -> None:
        workflow_run = make_workflow_run(head_sha="not-a-commit-sha")
        result = self.run_publisher(
            make_scenario(workflow_run, workflow_runs=[workflow_run])
        )
        self.assertTrue(
            any(
                "valid commit SHA" in failure
                for failure in result["failures"]
            ),
            result,
        )
        self.assert_no_writes(result)
        self.assertEqual([], result["calls"])

    def test_empty_run_pull_requests_uses_commit_association_fallback(
        self,
    ) -> None:
        context_run = make_workflow_run(run_id=301, pr_numbers=())
        target_general = make_workflow_run(run_id=301, pr_numbers=(42,))
        target_windows = make_workflow_run(
            WINDOWS_WORKFLOW,
            WINDOWS_WORKFLOW_PATH,
            run_id=302,
            pr_numbers=(42,),
        )
        names = artifact_names()
        result = self.run_publisher(
            make_scenario(
                context_run,
                pull_requests={
                    # The association response may put an invalid PR first.
                    41: make_pull_request(41, state="closed"),
                    42: make_pull_request(42),
                },
                associated_pull_requests=[{"number": 41}, {"number": 42}],
                workflow_runs=[target_general, target_windows],
                artifacts_by_run={
                    301: [
                        make_artifact(names["linux"], 3001),
                        make_artifact(names["macos"], 3002),
                        make_artifact(names["android"], 3003),
                    ],
                    302: [make_artifact(names["windows"], 3004)],
                },
            )
        )
        self.assertEqual([], result["failures"], result)
        self.assertEqual(
            1,
            sum(
                (
                    call["method"] ==
                    "repos.listPullRequestsAssociatedWithCommit"
                )
                for call in result["calls"]
            ),
        )
        self.assertEqual(
            [41, 42, 42],
            [
                call["pull_number"]
                for call in result["calls"]
                if call["method"] == "pulls.get"
            ],
        )
        self.assertEqual(42, result["creates"][0]["issue_number"])
        self.assertIn(
            f"ccb-pr-artifacts-head: {HEAD_SHA}",
            result["creates"][0]["body"],
        )

    def test_pr_and_run_repository_and_head_guards_reject_wrong_pr(
        self,
    ) -> None:
        baseline_run = make_workflow_run(run_id=241)
        baseline_pr = make_pull_request()
        cases: list[tuple[str, dict[str, Any], dict[str, Any]]] = [
            (
                "closed PR",
                {"state": "closed"},
                baseline_run,
            ),
            (
                "draft PR",
                {"draft": True},
                baseline_run,
            ),
            (
                "wrong base branch",
                {
                    "base": {
                        "ref": "develop",
                        "repo": {"full_name": CURRENT_REPOSITORY},
                    }
                },
                baseline_run,
            ),
            (
                "wrong base repository",
                {
                    "base": {
                        "ref": "master",
                        "repo": {"full_name": "other/repository"},
                    }
                },
                baseline_run,
            ),
            (
                "wrong PR head repository",
                {
                    "head": {
                        "repo": {"full_name": "other/fork"},
                        "sha": HEAD_SHA,
                    }
                },
                baseline_run,
            ),
            (
                "wrong PR head SHA",
                {
                    "head": {
                        "repo": {"full_name": HEAD_REPOSITORY},
                        "sha": OTHER_SHA,
                    }
                },
                baseline_run,
            ),
            (
                "wrong workflow head repository",
                {},
                dict(
                    baseline_run,
                    head_repository={"full_name": "other/fork"},
                ),
            ),
        ]
        for description, pr_changes, workflow_run in cases:
            with self.subTest(description=description):
                pull_request = copy.deepcopy(baseline_pr)
                pull_request.update(copy.deepcopy(pr_changes))
                result = self.run_publisher(
                    make_scenario(
                        workflow_run,
                        pull_requests={42: pull_request},
                        workflow_runs=[workflow_run],
                    )
                )
                self.assertEqual([], result["failures"], result)
                self.assert_no_writes(result)
                self.assertEqual([], self.artifact_calls(result))

    def test_wrong_source_run_path_or_repository_cannot_supply_artifacts(
        self,
    ) -> None:
        names = artifact_names()
        general = make_workflow_run(
            run_id=245,
            updated_at="2026-08-31T00:00:00Z",
        )
        wrong_path = make_workflow_run(
            run_id=246,
            path=".github/workflows/other.yml",
            updated_at="2026-08-31T03:00:00Z",
        )
        wrong_repository = make_workflow_run(
            run_id=247,
            head_repo="other/fork",
            updated_at="2026-08-31T04:00:00Z",
        )
        wrong_name = make_workflow_run(
            run_id=249,
            name="Unexpected source workflow",
            path=GENERAL_WORKFLOW_PATH,
            updated_at="2026-08-31T05:00:00Z",
        )
        wrong_sha = make_workflow_run(
            run_id=250,
            head_sha=OTHER_SHA,
            updated_at="2026-08-31T06:00:00Z",
        )
        wrong_pr = make_workflow_run(
            run_id=251,
            pr_numbers=(41,),
            updated_at="2026-08-31T07:00:00Z",
        )
        windows = make_workflow_run(
            WINDOWS_WORKFLOW,
            WINDOWS_WORKFLOW_PATH,
            run_id=248,
        )
        result = self.run_publisher(
            make_scenario(
                general,
                workflow_runs=[
                    wrong_path,
                    wrong_repository,
                    wrong_name,
                    wrong_sha,
                    wrong_pr,
                    general,
                    windows,
                ],
                artifacts_by_run={
                    245: [
                        make_artifact(names["linux"], 2451),
                        make_artifact(names["macos"], 2452),
                        make_artifact(names["android"], 2453),
                    ],
                    246: [make_artifact(names["linux"], 2461)],
                    247: [make_artifact(names["linux"], 2471)],
                    249: [make_artifact(names["linux"], 2491)],
                    250: [make_artifact(names["linux"], 2501)],
                    251: [make_artifact(names["linux"], 2511)],
                    248: [make_artifact(names["windows"], 2484)],
                },
            )
        )
        body = self.body_from_single_write(result)
        for artifact_id in (2451, 2452, 2453, 2484):
            self.assertIn(f"/artifacts/{artifact_id}", body)
        for artifact_id in (2461, 2471, 2491, 2501, 2511):
            self.assertNotIn(f"/artifacts/{artifact_id}", body)

    def test_two_pull_requests_sharing_sha_do_not_cross_publish_artifacts(
        self,
    ) -> None:
        names_41 = artifact_names(41)
        names_42 = artifact_names(42)
        context_run = make_workflow_run(run_id=252, pr_numbers=(42,))
        other_general = make_workflow_run(
            run_id=251,
            pr_numbers=(41,),
            updated_at="2026-08-31T02:00:00Z",
        )
        target_general = make_workflow_run(
            run_id=252,
            pr_numbers=(42,),
            updated_at="2026-08-31T01:00:00Z",
        )
        other_windows = make_workflow_run(
            WINDOWS_WORKFLOW,
            WINDOWS_WORKFLOW_PATH,
            run_id=253,
            pr_numbers=(41,),
            updated_at="2026-08-31T02:00:00Z",
        )
        target_windows = make_workflow_run(
            WINDOWS_WORKFLOW,
            WINDOWS_WORKFLOW_PATH,
            run_id=254,
            pr_numbers=(42,),
            updated_at="2026-08-31T01:00:00Z",
        )
        result = self.run_publisher(
            make_scenario(
                context_run,
                pull_requests={
                    41: make_pull_request(41),
                    42: make_pull_request(42),
                },
                workflow_runs=[
                    other_general,
                    target_general,
                    other_windows,
                    target_windows,
                ],
                artifacts_by_run={
                    251: [make_artifact(names_41["linux"], 2501)],
                    253: [make_artifact(names_41["windows"], 2504)],
                    252: [
                        make_artifact(names_42["linux"], 2505),
                        make_artifact(names_42["macos"], 2506),
                        make_artifact(names_42["android"], 2507),
                    ],
                    254: [make_artifact(names_42["windows"], 2508)],
                },
            )
        )
        body = self.body_from_single_write(result)
        for artifact_id in (2505, 2506, 2507, 2508):
            self.assertIn(f"/artifacts/{artifact_id}", body)
        for artifact_id in (2501, 2504):
            self.assertNotIn(f"/artifacts/{artifact_id}", body)
        self.assertEqual(42, result["creates"][0]["issue_number"])

    def test_requested_event_publishes_pending_rows_without_artifact_lookup(
        self,
    ) -> None:
        workflow_run = make_workflow_run(
            run_id=261,
            status="requested",
            conclusion=None,
        )
        result = self.run_publisher(
            make_scenario(
                workflow_run,
                action="requested",
                workflow_runs=[workflow_run],
                artifacts_by_run={
                    261: [make_artifact(artifact_names()["linux"], 2601)]
                },
            )
        )
        body = self.body_from_single_write(result)
        self.assertEqual([], result["failures"], result)
        self.assertEqual([], self.artifact_calls(result))
        self.assertEqual(4, body.count("⏳ pending"))
        self.assertIn(f"ccb-pr-artifacts-head: {HEAD_SHA}", body)

    def test_requested_event_is_idempotent_for_existing_head_marker(
        self,
    ) -> None:
        workflow_run = make_workflow_run(
            run_id=262,
            status="requested",
            conclusion=None,
        )
        existing = (
            f"{BEGIN_MARKER}\n"
            f"<!-- ccb-pr-artifacts-head: {HEAD_SHA} -->\n"
            f"{END_MARKER}"
        )
        result = self.run_publisher(
            make_scenario(
                workflow_run,
                action="requested",
                workflow_runs=[workflow_run],
                comments=[marker_comment(2602, existing)],
            )
        )
        self.assertEqual([], result["failures"], result)
        self.assert_no_writes(result)
        self.assertEqual([], self.artifact_calls(result))

    def test_only_one_existing_bot_marker_comment_is_updated(self) -> None:
        existing = (
            f"{BEGIN_MARKER}\n"
            "<!-- ccb-pr-artifacts-head: old-head -->\n"
            "old content\n"
            f"{END_MARKER}"
        )
        comments = [
            marker_comment(2701, existing),
            marker_comment(2702, "ordinary bot comment without a marker"),
            marker_comment(
                2703,
                f"{BEGIN_MARKER}\nhuman-owned\n{END_MARKER}",
                login="maintainer",
            ),
        ]
        result = self.run_publisher(
            self.successful_scenario(comments=comments)
        )
        self.assertEqual([], result["failures"], result)
        self.assertEqual(
            [2701], [update["comment_id"] for update in result["updates"]]
        )
        self.assertEqual([], result["creates"])

    def test_duplicate_bot_marker_comments_fail_without_writing(self) -> None:
        body = f"{BEGIN_MARKER}\nold\n{END_MARKER}"
        workflow_run = make_workflow_run(
            run_id=281,
            status="requested",
            conclusion=None,
        )
        result = self.run_publisher(
            make_scenario(
                workflow_run,
                action="requested",
                workflow_runs=[workflow_run],
                comments=[
                    marker_comment(2801, body),
                    marker_comment(2802, body),
                ],
            )
        )
        self.assertTrue(
            any(
                "Multiple workflow-owned PR artifact comments" in failure
                for failure in result["failures"]
            ),
            result,
        )
        self.assert_no_writes(result)

    def test_repeated_marker_tokens_fail_without_writing(self) -> None:
        workflow_run = make_workflow_run(
            run_id=291,
            status="requested",
            conclusion=None,
        )
        for description, body in (
            (
                "repeated begin",
                f"{BEGIN_MARKER}\n{BEGIN_MARKER}\n{END_MARKER}",
            ),
            (
                "repeated end",
                f"{BEGIN_MARKER}\n{END_MARKER}\n{END_MARKER}",
            ),
            (
                "missing end",
                f"{BEGIN_MARKER}\nold content",
            ),
        ):
            with self.subTest(description=description):
                result = self.run_publisher(
                    make_scenario(
                        workflow_run,
                        action="requested",
                        workflow_runs=[workflow_run],
                        comments=[marker_comment(2901, body)],
                    )
                )
                self.assertTrue(
                    any(
                        "malformed markers" in failure
                        for failure in result["failures"]
                    ),
                    result,
                )
                self.assert_no_writes(result)


if __name__ == "__main__":
    unittest.main()
