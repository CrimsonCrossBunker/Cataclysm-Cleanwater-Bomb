from __future__ import annotations

import json
import re
import shutil
import subprocess
import textwrap
import unittest
from pathlib import Path
from typing import Any


ROOT = Path(__file__).resolve().parents[2]
WORKFLOW_PATH = ROOT / ".github/workflows/publish-pr-artifacts.yml"
TEST_MATRIX_PATH = ROOT / "ai/test-matrix.yml"

OWNER = "CrimsonCrossBunker"
REPOSITORY = "Cataclysm-Cleanwater-Bomb"
CURRENT_REPOSITORY = f"{OWNER}/{REPOSITORY}"
ACTIONS_RUNS_URL = f"https://github.com/{CURRENT_REPOSITORY}/actions/runs"
GENERAL_WORKFLOW = "General build matrix"
GENERAL_WORKFLOW_PATH = ".github/workflows/matrix.yml"
WINDOWS_WORKFLOW = "Cataclysm Windows build"
WINDOWS_WORKFLOW_PATH = ".github/workflows/msvc-full-features.yml"
HEAD_REPOSITORY = "contributor/Cataclysm-Cleanwater-Bomb"
HEAD_SHA = "a" * 40
OTHER_SHA = "b" * 40
FUTURE_EXPIRY = "2999-01-01T00:00:00Z"
PAST_EXPIRY = "2000-01-01T00:00:00Z"
BEGIN_MARKER = "<!-- BEGIN ccb-pr-artifacts -->"
END_MARKER = "<!-- END ccb-pr-artifacts -->"


def extract_publisher_script(workflow: str) -> str:
    """Extract the script from the named github-script step, like YAML does."""

    step_matches = list(
        re.finditer(
            r"(?m)^      - name: Publish fixed artifact links\s*$", workflow
        )
    )
    if len(step_matches) != 1:
        raise ValueError(
            "publish workflow must contain exactly one publisher step"
        )

    step_start = step_matches[0].start()
    script_match = re.search(
        r"(?m)^          script: \|\s*$", workflow[step_start:]
    )
    if script_match is None:
        raise ValueError("publisher step must contain an inline script block")

    block_start = step_start + script_match.end()
    script_lines: list[str] = []
    for line in workflow[block_start:].splitlines():
        if not line.strip():
            script_lines.append("")
            continue
        indentation = len(line) - len(line.lstrip(" "))
        if indentation <= 10:
            break
        if indentation < 12:
            raise ValueError("publisher script has an invalid indentation")
        script_lines.append(line[12:])

    script = "\n".join(script_lines).rstrip()
    if not script:
        raise ValueError("publisher script must not be empty")
    return f"{script}\n"


PUBLISHER_SCRIPT = extract_publisher_script(
    WORKFLOW_PATH.read_text(encoding="utf-8")
)


# The production step receives these three objects from actions/github-script.
# Keep the harness deliberately small: all publisher decisions remain in the
# extracted workflow script and are exercised through AsyncFunction.
NODE_HARNESS = textwrap.dedent(
    r"""
    (async () => {
    const fs = require('fs');
    const input = JSON.parse(fs.readFileSync(0, 'utf8'));
    const scenario = input.scenario;
    const calls = [];
    const updates = [];
    const creates = [];
    const failures = [];
    const infos = [];
    const debugs = [];

    const pullRequests = scenario.pull_requests || {};
    const artifactsByRun = scenario.artifacts_by_run || {};
    const artifactErrors = scenario.artifact_errors || {};

    const github = {
      rest: {
        pulls: {
          get: async ({ pull_number }) => {
            calls.push({ method: 'pulls.get', pull_number });
            const data = pullRequests[String(pull_number)];
            if (!data) {
              throw new Error(`missing pull request ${pull_number}`);
            }
            return { data };
          },
        },
        repos: {
          listPullRequestsAssociatedWithCommit: async args => {
            calls.push({
              method: 'repos.listPullRequestsAssociatedWithCommit',
              commit_sha: args.commit_sha,
            });
            return { data: scenario.associated_pull_requests || [] };
          },
        },
        actions: {
          listWorkflowRunsForRepo: async args => {
            calls.push({
              method: 'actions.listWorkflowRunsForRepo',
              head_sha: args.head_sha,
            });
            return { data: { workflow_runs: scenario.workflow_runs || [] } };
          },
          listWorkflowRunArtifacts: async args => {
            calls.push({
              method: 'actions.listWorkflowRunArtifacts',
              run_id: args.run_id,
            });
            if (artifactErrors[String(args.run_id)]) {
              throw new Error(artifactErrors[String(args.run_id)]);
            }
            return {
              data: { artifacts: artifactsByRun[String(args.run_id)] || [] },
            };
          },
        },
        issues: {
          listComments: async args => {
            calls.push({
              method: 'issues.listComments',
              issue_number: args.issue_number,
            });
            return { data: scenario.comments || [] };
          },
          updateComment: async args => {
            calls.push({
              method: 'issues.updateComment',
              comment_id: args.comment_id,
            });
            updates.push(args);
          },
          createComment: async args => {
            calls.push({
              method: 'issues.createComment',
              issue_number: args.issue_number,
            });
            creates.push(args);
          },
        },
      },
      paginate: async (_method, args) => {
        calls.push({ method: 'paginate', issue_number: args.issue_number });
        return scenario.comments || [];
      },
    };

    const context = {
      repo: {
        owner: scenario.owner,
        repo: scenario.repo,
      },
      payload: {
        action: scenario.action,
        workflow_run: scenario.workflow_run,
      },
    };

    const core = {
      info: message => infos.push(String(message)),
      debug: message => debugs.push(String(message)),
      setFailed: message => failures.push(String(message)),
    };

    const result = { calls, updates, creates, failures, infos, debugs };
    try {
      const AsyncFunction =
        Object.getPrototypeOf(async function () {}).constructor;
      const execute = new AsyncFunction(
        'github', 'context', 'core', input.script
      );
      await execute(github, context, core);
    } catch (error) {
      result.thrown = String(error && error.stack ? error.stack : error);
    }
    process.stdout.write(JSON.stringify(result));
    })().catch(error => {
      process.stderr.write(String(error && error.stack ? error.stack : error));
      process.exitCode = 1;
    });
    """
).strip()


def make_pull_request(
    number: int = 42,
    *,
    state: str = "open",
    merged: bool = False,
    draft: bool = False,
    base_ref: str = "master",
    base_repo: str = CURRENT_REPOSITORY,
    head_repo: str = HEAD_REPOSITORY,
    head_sha: str = HEAD_SHA,
) -> dict[str, Any]:
    return {
        "number": number,
        "state": state,
        "merged": merged,
        "draft": draft,
        "base": {"ref": base_ref, "repo": {"full_name": base_repo}},
        "head": {"repo": {"full_name": head_repo}, "sha": head_sha},
    }


def make_workflow_run(
    name: str = GENERAL_WORKFLOW,
    path: str = GENERAL_WORKFLOW_PATH,
    *,
    run_id: int = 101,
    pr_numbers: tuple[int, ...] = (42,),
    head_repo: str = HEAD_REPOSITORY,
    head_sha: str = HEAD_SHA,
    status: str = "completed",
    conclusion: str | None = "success",
    updated_at: str = "2026-08-31T00:00:00Z",
) -> dict[str, Any]:
    return {
        "id": run_id,
        "name": name,
        "path": path,
        "event": "pull_request",
        "head_sha": head_sha,
        "head_repository": {"full_name": head_repo},
        "pull_requests": [{"number": number} for number in pr_numbers],
        "status": status,
        "conclusion": conclusion,
        "updated_at": updated_at,
    }


def make_artifact(
    name: str,
    artifact_id: int,
    *,
    expired: bool = False,
    expires_at: str = FUTURE_EXPIRY,
) -> dict[str, Any]:
    return {
        "name": name,
        "id": artifact_id,
        "expired": expired,
        "expires_at": expires_at,
    }


def artifact_names(pr_number: int = 42) -> dict[str, str]:
    return {
        "linux": f"ccb-pr-linux-tiles-pr-{pr_number}",
        "macos": f"ccb-pr-macos-tiles-pr-{pr_number}",
        "android": f"ccb-pr-android-arm64-v8a-pr-{pr_number}",
        "windows": f"ccb-pr-windows-tiles-x64-pr-{pr_number}",
    }


def make_scenario(
    workflow_run: dict[str, Any],
    *,
    action: str = "completed",
    pull_requests: dict[int, dict[str, Any]] | None = None,
    workflow_runs: list[dict[str, Any]] | None = None,
    associated_pull_requests: list[dict[str, Any]] | None = None,
    artifacts_by_run: dict[int, list[dict[str, Any]]] | None = None,
    artifact_errors: dict[int, str] | None = None,
    comments: list[dict[str, Any]] | None = None,
) -> dict[str, Any]:
    return {
        "owner": OWNER,
        "repo": REPOSITORY,
        "action": action,
        "workflow_run": workflow_run,
        "pull_requests": {
            str(number): pull_request
            for number, pull_request in (
                pull_requests or {42: make_pull_request()}
            ).items()
        },
        "workflow_runs": workflow_runs or [],
        "associated_pull_requests": associated_pull_requests or [],
        "artifacts_by_run": {
            str(run_id): artifacts
            for run_id, artifacts in (artifacts_by_run or {}).items()
        },
        "artifact_errors": {
            str(run_id): message
            for run_id, message in (artifact_errors or {}).items()
        },
        "comments": comments or [],
    }


def marker_comment(
    comment_id: int,
    body: str,
    *,
    login: str = "github-actions[bot]",
) -> dict[str, Any]:
    return {"id": comment_id, "user": {"login": login}, "body": body}


class PublishPrArtifactsTestBase(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.workflow = WORKFLOW_PATH.read_text(encoding="utf-8")
        cls.script = PUBLISHER_SCRIPT
        cls.node = shutil.which("node")
        if cls.node is None:
            raise RuntimeError(
                "Node.js is required for publisher contract tests"
            )

    def run_publisher(self, scenario: dict[str, Any]) -> dict[str, Any]:
        request = json.dumps(
            {"script": self.script, "scenario": scenario},
            separators=(",", ":"),
        )
        completed = subprocess.run(
            [self.node, "-e", NODE_HARNESS],
            cwd=ROOT,
            input=request,
            text=True,
            capture_output=True,
            check=False,
            timeout=20,
        )
        self.assertEqual(
            completed.returncode,
            0,
            msg=(
                f"Node harness failed:\n{completed.stderr}\n"
                f"{completed.stdout}"
            ),
        )
        try:
            result = json.loads(completed.stdout)
        except json.JSONDecodeError as error:
            self.fail(
                "Node harness did not return JSON: "
                f"{error}\n{completed.stdout}"
            )
        self.assertNotIn("thrown", result, result.get("thrown"))
        return result

    def body_from_single_write(self, result: dict[str, Any]) -> str:
        writes = result["updates"] + result["creates"]
        self.assertEqual(1, len(writes), result)
        return writes[0]["body"]

    def assert_no_writes(self, result: dict[str, Any]) -> None:
        self.assertEqual([], result["updates"], result)
        self.assertEqual([], result["creates"], result)

    def artifact_calls(self, result: dict[str, Any]) -> list[dict[str, Any]]:
        return [
            call
            for call in result["calls"]
            if call["method"] == "actions.listWorkflowRunArtifacts"
        ]

    def assert_artifact_run_ids(
        self,
        result: dict[str, Any],
        expected_run_ids: set[int],
    ) -> None:
        queried_run_ids = {
            call["run_id"] for call in self.artifact_calls(result)
        }
        self.assertTrue(expected_run_ids.issubset(queried_run_ids), result)
        self.assertTrue(queried_run_ids.issubset(expected_run_ids), result)

    def successful_scenario(
        self,
        *,
        comments: list[dict[str, Any]] | None = None,
        pull_requests: dict[int, dict[str, Any]] | None = None,
    ) -> dict[str, Any]:
        names = artifact_names()
        general = make_workflow_run(run_id=101)
        windows = make_workflow_run(
            WINDOWS_WORKFLOW,
            WINDOWS_WORKFLOW_PATH,
            run_id=102,
        )
        return make_scenario(
            general,
            pull_requests=pull_requests,
            workflow_runs=[general, windows],
            artifacts_by_run={
                101: [
                    make_artifact(names["linux"], 1001),
                    make_artifact(names["macos"], 1002),
                    make_artifact(names["android"], 1003),
                ],
                102: [make_artifact(names["windows"], 1004)],
            },
            comments=comments,
        )
