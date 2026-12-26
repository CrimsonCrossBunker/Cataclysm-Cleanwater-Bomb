#!/usr/bin/env python3
"""Sweep worker thread counts (0/2/4) for vision, render, AI, and MT."""

from __future__ import annotations

import argparse
import json
from pathlib import Path
import sys
from typing import Any

SCRIPT_DIR = Path(__file__).resolve().parent
if str(SCRIPT_DIR) not in sys.path:
    sys.path.insert(0, str(SCRIPT_DIR))

import common  # noqa: E402
import make_fixture  # noqa: E402


def run_single(
    worktree: Path,
    binary: Path,
    dense_ud: Path,
    out_dir: Path,
    world_name: str,
    label: str,
    opts: dict[str, str],
) -> dict[str, Any]:
    common.setup_sys_path(worktree)
    import analyze_frame_profile  # type: ignore

    csv_path = out_dir / f"{label}.csv"
    ud = common.clone_fixture(dense_ud, out_dir, f"ud_{label}", opts)
    bc = common.BenchClient(
        worktree, binary, profile_csv=csv_path, client_name="ccb-worker-sweep"
    )
    try:
        bc.launch_and_connect(
            ud, world=world_name, extra_args=["--world", world_name]
        )
        bc.enter_loaded_world()
        info = common.walk_cardinal(bc.client, steps=300)
    finally:
        bc.close()
    rows = analyze_frame_profile.read_frame_csv(csv_path)
    return {
        "label": label,
        "options": opts,
        "info": info,
        "in_world_summary": common.summarize_in_world(worktree, rows, top_n=5),
    }


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--worktree", type=Path, default=common.REPO_ROOT)
    parser.add_argument("--binary", type=Path, default=None)
    parser.add_argument("--out-dir", type=Path, required=True)
    parser.add_argument("--dense-fixture", type=Path, default=None)
    parser.add_argument("--base-fixture", type=Path, default=None)
    parser.add_argument("--world", type=str, default=common.DEFAULT_WORLD_NAME)
    parser.add_argument("--seed", type=int, default=common.DEFAULT_SEED)
    args = parser.parse_args(argv)

    worktree = args.worktree.resolve()
    binary = (
        args.binary.resolve()
        if args.binary
        else common.default_binary(worktree)
    )
    out_dir = args.out_dir.resolve()
    out_dir.mkdir(parents=True, exist_ok=True)

    if args.dense_fixture:
        dense_ud = args.dense_fixture.resolve()
        world_name = args.world
    else:
        if args.base_fixture:
            base_ud = args.base_fixture.resolve()
            world_name = args.world
        else:
            base_ud, world_name = make_fixture.create_base_fixture(
                worktree,
                binary,
                out_dir / f"fixture_seed{args.seed}",
                seed=args.seed,
            )
        dense_ud = make_fixture.create_dense_city_fixture(
            worktree,
            binary,
            base_ud,
            out_dir / "fixture_dense_city",
            world_name,
        )

    base = {
        "FRAME_RATE_LIMIT": "auto",
        "SMOOTH_CAMERA": "true",
        "VISION_PREPARATION_WORKERS": "0",
        "RENDER_PREPARATION_WORKERS": "0",
        "AI_REACHABILITY_WORKERS": "0",
        "MULTITHREADING_ENABLED": "false",
        "THREAD_POOL_WORKERS": "0",
    }
    cases = [
        ("vision_w0", {**base, "VISION_PREPARATION_WORKERS": "0"}),
        ("vision_w2", {**base, "VISION_PREPARATION_WORKERS": "2"}),
        ("vision_w4", {**base, "VISION_PREPARATION_WORKERS": "4"}),
        (
            "render_w0",
            {
                **base,
                "VISION_PREPARATION_WORKERS": "4",
                "RENDER_PREPARATION_WORKERS": "0",
            },
        ),
        (
            "render_w2",
            {
                **base,
                "VISION_PREPARATION_WORKERS": "4",
                "RENDER_PREPARATION_WORKERS": "2",
            },
        ),
        (
            "render_w4",
            {
                **base,
                "VISION_PREPARATION_WORKERS": "4",
                "RENDER_PREPARATION_WORKERS": "4",
            },
        ),
        (
            "ai_w0",
            {
                **base,
                "VISION_PREPARATION_WORKERS": "4",
                "AI_REACHABILITY_WORKERS": "0",
            },
        ),
        (
            "ai_w2",
            {
                **base,
                "VISION_PREPARATION_WORKERS": "4",
                "AI_REACHABILITY_WORKERS": "2",
            },
        ),
        (
            "ai_w4",
            {
                **base,
                "VISION_PREPARATION_WORKERS": "4",
                "AI_REACHABILITY_WORKERS": "4",
            },
        ),
    ]
    results = {}
    for label, opts in cases:
        print(f"[sweep] {label}...", flush=True)
        results[label] = run_single(
            worktree, binary, dense_ud, out_dir, world_name, label, opts
        )
    out_json = out_dir / "worker_sweep_results.json"
    out_json.write_text(json.dumps(results, indent=2), encoding="utf-8")
    print(f"Wrote {out_json}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
