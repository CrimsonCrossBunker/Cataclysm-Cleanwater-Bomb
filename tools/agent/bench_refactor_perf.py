#!/usr/bin/env python3
"""Benchmark fixed-seed simulation speed and warm-ccache rebuild time.

Measures two Phase 0 / Q3 refactoring metrics:
1. Fixed-seed N-turn headless simulation via `./cataclysm --dev-bridge`.
2. Warm-ccache incremental rebuild of `./cataclysm` after adding a single
   comment line to `src/character.h`, then cleanly restoring `src/character.h`.
"""

from __future__ import annotations

import argparse
from datetime import datetime, timezone
import json
import os
from pathlib import Path
import platform
import shutil
import statistics
import subprocess
import sys
import tempfile
import time
from typing import Any


REPO_ROOT = Path(__file__).resolve().parents[2]
DEV_MCP_DIR = REPO_ROOT / "tools" / "dev_mcp"
DEFAULT_OUTPUT = REPO_ROOT / "ai" / "refactor" / "perf-baseline.json"
TOUCH_MARKER = b"\n// bench_refactor_perf touch\n"


def _load_dev_bridge_manager() -> type[Any]:
    if str(DEV_MCP_DIR) not in sys.path:
        sys.path.insert(0, str(DEV_MCP_DIR))
    from server import DevBridgeManager  # type: ignore import-not-found

    return DevBridgeManager


def _git_head() -> str:
    res = subprocess.run(
        ["git", "rev-parse", "HEAD"],
        cwd=REPO_ROOT,
        check=True,
        stdout=subprocess.PIPE,
        text=True,
    )
    return res.stdout.strip()


def _enter_new_world(mgr: Any) -> None:
    screen = mgr._rpc("screen_text")
    lines = [line for line in screen.get("lines", []) if line.strip()]
    joined = "\n".join(lines)
    if (
        "Lua" in joined
        or "Enter" in joined
        or "Space" in joined
        or "MOTD" not in joined
    ):
        mgr._rpc("send_keys", {"keys": ["ENTER"], "wait_ms": 5000})

    mgr._rpc("send_keys", {"keys": ["w", "ENTER", "f", "Y"], "wait_ms": 15000})
    nav = mgr._rpc("send_keys", {"keys": ["n", "d"], "wait_ms": 45000})
    st = mgr._rpc("status")
    if not st.get("in_world"):
        raise RuntimeError(
            f"Failed to enter world: status={st}, nav={nav}"
        )


def _run_single_sim(
    manager_cls: type[Any],
    binary: Path,
    seed: int,
    turns: int,
    timeout_sec: float,
) -> dict[str, Any]:
    tmpdir = Path(tempfile.mkdtemp(prefix="ccb_perf_bench_"))
    userdir = tmpdir / "user"
    userdir.mkdir(parents=True, exist_ok=True)
    mgr = manager_cls()
    try:
        t_start = time.perf_counter()
        mgr.launch(
            binary_path=str(binary),
            userdir=str(userdir),
            noverify=True,
            extra_args=["--seed", str(seed)],
            timeout_sec=timeout_sec,
        )
        _enter_new_world(mgr)
        cleared = mgr._rpc(
            "debug_action",
            {"action": "clear_monsters", "radius": 120},
        )
        startup_sec = time.perf_counter() - t_start

        mgr._rpc("drain_errors")
        st0 = mgr._rpc("status")
        turn_start = st0.get("turn")

        total_stepped = 0
        chunk_timings: list[float] = []
        turn_before_first: int | None = None
        turn_after_last: int | None = None

        t_sim0 = time.perf_counter()
        while total_stepped < turns:
            batch = min(100, turns - total_stepped)
            c0 = time.perf_counter()
            res = mgr._rpc(
                "step_turn",
                {"turns": batch, "process_activities": True},
                timeout=max(timeout_sec, 60.0),
            )
            chunk_timings.append(round(time.perf_counter() - c0, 6))
            if not res.get("ok"):
                raise RuntimeError(f"step_turn failed: {res}")
            if res.get("game_over"):
                raise RuntimeError(f"Unexpected game_over during bench: {res}")
            stepped = int(res.get("turns_stepped", 0))
            if stepped <= 0:
                raise RuntimeError(f"step_turn made no progress: {res}")
            if turn_before_first is None:
                turn_before_first = int(res.get("turn_before", 0))
            turn_after_last = int(res.get("turn_after", 0))
            total_stepped += stepped
        elapsed_sec = time.perf_counter() - t_sim0

        errs = mgr._rpc("drain_errors")
        if (
            errs.get("total_debugmsg_count", -1) != 0
            or errs.get("count", -1) != 0
        ):
            raise RuntimeError(f"Unexpected debugmsg errors: {errs}")

        mgr.stop()
        return {
            "startup_sec": round(startup_sec, 6),
            "monsters_cleared": int(cleared.get("removed", 0)),
            "elapsed_sec": round(elapsed_sec, 6),
            "ms_per_turn": round((elapsed_sec * 1000.0) / total_stepped, 6),
            "turns_stepped": total_stepped,
            "status_turn_start": turn_start,
            "turn_before": turn_before_first,
            "turn_after": turn_after_last,
            "chunk_timings_sec": chunk_timings,
        }
    finally:
        try:
            mgr.stop()
        except Exception:
            pass
        shutil.rmtree(tmpdir, ignore_errors=True)


def run_simulation_benchmark(
    binary: Path,
    seed: int,
    turns: int,
    runs: int,
    timeout_sec: float,
) -> dict[str, Any]:
    if not binary.is_file():
        raise FileNotFoundError(f"Cataclysm binary not found: {binary}")
    manager_cls = _load_dev_bridge_manager()
    run_results = [
        _run_single_sim(manager_cls, binary, seed, turns, timeout_sec)
        for _ in range(runs)
    ]
    elapsed_list = [r["elapsed_sec"] for r in run_results]
    ms_list = [r["ms_per_turn"] for r in run_results]
    return {
        "binary": str(binary.relative_to(REPO_ROOT))
        if binary.is_relative_to(REPO_ROOT)
        else str(binary),
        "seed": seed,
        "turns": turns,
        "runs_count": runs,
        "mean_sec": round(statistics.mean(elapsed_list), 6),
        "median_sec": round(statistics.median(elapsed_list), 6),
        "min_sec": round(min(elapsed_list), 6),
        "max_sec": round(max(elapsed_list), 6),
        "stdev_sec": round(
            statistics.stdev(elapsed_list) if len(elapsed_list) > 1 else 0.0,
            6,
        ),
        "mean_ms_per_turn": round(statistics.mean(ms_list), 6),
        "runs": run_results,
    }


def _make_cmd(odir: str, jobs: int, target: str) -> list[str]:
    return [
        "make",
        f"-j{jobs}",
        "CCACHE=1",
        "RELEASE=1",
        "LOCALIZE=0",
        "ASTYLE=0",
        "LINTJSON=0",
        "TESTS=0",
        f"ODIR={odir}",
        target,
    ]


def _run_make(cmd: list[str]) -> tuple[float, int]:
    t0 = time.perf_counter()
    proc = subprocess.run(
        cmd,
        cwd=REPO_ROOT,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        text=True,
    )
    elapsed = time.perf_counter() - t0
    if proc.returncode != 0:
        tail = "\n".join(proc.stdout.splitlines()[-40:])
        raise RuntimeError(
            f"Make command failed (rc={proc.returncode}): "
            f"{' '.join(cmd)}\n{tail}"
        )
    compiled_units = sum(
        1
        for line in proc.stdout.splitlines()
        if " -c " in line and ("ccache " in line or "g++" in line)
    )
    return elapsed, compiled_units


def run_incremental_rebuild_benchmark(
    odir: str,
    jobs: int,
    target: str,
) -> dict[str, Any]:
    char_h = REPO_ROOT / "src" / "character.h"
    diff_before = subprocess.run(
        ["git", "diff", "--exit-code", "src/character.h"],
        cwd=REPO_ROOT,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
    )
    if diff_before.returncode != 0:
        raise RuntimeError(
            "src/character.h has uncommitted changes before benchmark"
        )

    cmd = _make_cmd(odir, jobs, target)
    warm_noop_sec, warm_noop_units = _run_make(cmd)

    orig_bytes = char_h.read_bytes()
    orig_stat = char_h.stat()
    try:
        char_h.write_bytes(orig_bytes + TOUCH_MARKER)
        rebuild_sec, compiled_units = _run_make(cmd)
    finally:
        char_h.write_bytes(orig_bytes)
        os.utime(char_h, ns=(orig_stat.st_atime_ns, orig_stat.st_mtime_ns))

    diff_after = subprocess.run(
        ["git", "diff", "--exit-code", "src/character.h"],
        cwd=REPO_ROOT,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
    )
    if diff_after.returncode != 0:
        raise RuntimeError(
            "src/character.h was not cleanly restored after benchmark"
        )

    return {
        "command": " ".join(cmd),
        "odir": odir,
        "jobs": jobs,
        "target": target,
        "touched_file": "src/character.h",
        "warm_noop_build_sec": round(warm_noop_sec, 6),
        "warm_noop_compiled_units": warm_noop_units,
        "incremental_rebuild_sec": round(rebuild_sec, 6),
        "recompiled_units": compiled_units,
        "character_h_clean_after": True,
    }


def parse_args() -> argparse.Namespace:
    default_jobs = min(3, os.cpu_count() or 2)
    parser = argparse.ArgumentParser(
        description=(
            "Run fixed-seed simulation and warm-ccache incremental rebuild "
            "benchmarks."
        )
    )
    parser.add_argument("--output", type=Path, default=DEFAULT_OUTPUT)
    parser.add_argument(
        "--binary",
        type=Path,
        default=REPO_ROOT / "cataclysm",
    )
    parser.add_argument("--odir", default="build/obj-tests")
    parser.add_argument("--target", default="cataclysm")
    parser.add_argument("--jobs", type=int, default=default_jobs)
    parser.add_argument("--seed", type=int, default=20261125)
    parser.add_argument("--turns", type=int, default=1000)
    parser.add_argument("--sim-runs", type=int, default=3)
    parser.add_argument("--timeout-sec", type=float, default=45.0)
    parser.add_argument("--skip-sim", action="store_true")
    parser.add_argument("--skip-rebuild", action="store_true")
    return parser.parse_args()


def main() -> int:
    args = parse_args()
    report: dict[str, Any] = {
        "schema_version": 1,
        "generated_by": "python3 tools/agent/bench_refactor_perf.py",
        "git_head": _git_head(),
        "timestamp_utc": datetime.now(timezone.utc).strftime(
            "%Y-%m-%dT%H:%M:%SZ"
        ),
        "system": {
            "platform": platform.platform(),
            "cpu_count": os.cpu_count(),
            "python_version": platform.python_version(),
        },
    }

    if not args.skip_sim:
        report["simulation"] = run_simulation_benchmark(
            binary=args.binary.resolve(),
            seed=args.seed,
            turns=args.turns,
            runs=args.sim_runs,
            timeout_sec=args.timeout_sec,
        )

    if not args.skip_rebuild:
        report["incremental_rebuild"] = run_incremental_rebuild_benchmark(
            odir=args.odir,
            jobs=args.jobs,
            target=args.target,
        )

    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(
        json.dumps(report, ensure_ascii=False, indent=2, sort_keys=True)
        + "\n",
        encoding="utf-8",
    )
    print(f"Wrote perf baseline to {args.output}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
