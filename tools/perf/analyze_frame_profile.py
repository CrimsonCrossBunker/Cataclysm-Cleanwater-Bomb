#!/usr/bin/env python3
"""Analyze CCB_FRAME_PROFILE CSV exports and CCB_SLOW_TURN_MS debug logs."""

import argparse
import csv
import json
import math
import re
import sys
from collections import defaultdict
from dataclasses import dataclass
from pathlib import Path
from typing import Dict, List, Optional, Sequence

PHASES = (
    "input_poll",
    "sim_turn",
    "save_io",
    "map_shift_gen",
    "draw_cache_rebuild",
    "draw_terrain",
    "draw_entities",
    "draw_lightmap_fill",
    "draw_lighting",
    "draw_sidebar_ui",
    "present",
)

PHASE_COLUMNS = tuple(f"{p}_ms" for p in PHASES)

REQUIRED_COLUMNS = (
    "frame_idx",
    "timestamp_ms",
    "interval_ms",
    "frame_ms",
    "work_ms",
    "idle_sleep_ms",
    "idle_gap",
    *PHASE_COLUMNS,
    "lightmap_filled_layers",
    "draw_cache_rebuilt",
    "dominant_phase",
)

SLOW_LINE_RE = re.compile(r"(slow\s+[A-Za-z0-9_]+)\s*:\s*(.+)$")
KV_FLOAT_RE = re.compile(r"([A-Za-z0-9_]+)=([-+]?\d+(?:\.\d+)?)")
PROFILER_LOG_RE = re.compile(r"frame_profiler\[10s\]:\s*(.+)$")


@dataclass(frozen=True)
class FrameRow:
    frame_idx: int
    timestamp_ms: int
    interval_ms: float
    frame_ms: float
    work_ms: float
    idle_sleep_ms: float
    idle_gap: bool
    phases_ms: Dict[str, float]
    lightmap_filled_layers: int
    draw_cache_rebuilt: bool
    dominant_phase: str


def _parse_bool_flag(raw: str) -> bool:
    return raw.strip().lower() in ("1", "true", "yes")


def read_frame_csv(path: Path) -> List[FrameRow]:
    rows: List[FrameRow] = []
    with Path(path).open(newline="", encoding="utf-8") as stream:
        reader = csv.DictReader(stream)
        fieldnames = set(reader.fieldnames or [])
        missing = [c for c in REQUIRED_COLUMNS if c not in fieldnames]
        if missing:
            raise ValueError(f"{path}: missing required columns: {missing}")
        for line_no, raw in enumerate(reader, 2):
            if None in raw or any(
                raw.get(col) is None for col in REQUIRED_COLUMNS
            ):
                raise ValueError(f"{path}:{line_no}: malformed CSV row")
            phases = {p: float(raw[f"{p}_ms"]) for p in PHASES}
            rows.append(
                FrameRow(
                    frame_idx=int(raw["frame_idx"]),
                    timestamp_ms=int(raw["timestamp_ms"]),
                    interval_ms=float(raw["interval_ms"]),
                    frame_ms=float(raw["frame_ms"]),
                    work_ms=float(raw["work_ms"]),
                    idle_sleep_ms=float(raw["idle_sleep_ms"]),
                    idle_gap=_parse_bool_flag(raw["idle_gap"]),
                    phases_ms=phases,
                    lightmap_filled_layers=int(raw["lightmap_filled_layers"]),
                    draw_cache_rebuilt=_parse_bool_flag(
                        raw["draw_cache_rebuilt"]
                    ),
                    dominant_phase=raw["dominant_phase"].strip(),
                )
            )
    return rows


def percentile_sorted(sorted_vals: Sequence[float], frac: float) -> float:
    if not sorted_vals:
        return 0.0
    pos = frac * (len(sorted_vals) - 1)
    lo = int(math.floor(pos))
    hi = min(lo + 1, len(sorted_vals) - 1)
    t = pos - lo
    return sorted_vals[lo] + (sorted_vals[hi] - sorted_vals[lo]) * t


def _series_stats(values: Sequence[float]) -> Dict[str, float]:
    if not values:
        return {"avg": 0.0, "p50": 0.0, "p95": 0.0, "p99": 0.0, "max": 0.0}
    s = sorted(values)
    return {
        "avg": sum(s) / len(s),
        "p50": percentile_sorted(s, 0.50),
        "p95": percentile_sorted(s, 0.95),
        "p99": percentile_sorted(s, 0.99),
        "max": s[-1],
    }


def _row_top_dict(row: FrameRow) -> Dict[str, object]:
    return {
        "frame_idx": row.frame_idx,
        "timestamp_ms": row.timestamp_ms,
        "frame_ms": round(row.frame_ms, 3),
        "work_ms": round(row.work_ms, 3),
        "dominant_phase": row.dominant_phase,
        "idle_sleep_ms": round(row.idle_sleep_ms, 3),
        "idle_gap": row.idle_gap,
        "lightmap_filled_layers": row.lightmap_filled_layers,
        "draw_cache_rebuilt": row.draw_cache_rebuilt,
        "phases_ms": {p: round(row.phases_ms[p], 3) for p in PHASES},
    }


def summarize_frames(
    rows: Sequence[FrameRow], top_n: int = 10
) -> Dict[str, object]:
    n = len(rows)
    if n == 0:
        return {
            "total_frames": 0,
            "active_frames": 0,
            "idle_gap_frames": 0,
            "active_elapsed_ms": 0.0,
            "fps": 0.0,
            "jitter_ms": 0.0,
            "frame_ms": _series_stats(()),
            "work_ms": _series_stats(()),
            "stalls": {"gt33": 0, "gt50": 0, "gt100": 0, "gt100_work": 0},
            "lightmap_fill_frames": 0,
            "lightmap_fill_ratio": 0.0,
            "lightmap_filled_layers_total": 0,
            "draw_cache_rebuild_frames": 0,
            "draw_cache_rebuild_ratio": 0.0,
            "phases": {
                p: {
                    "avg_ms": 0.0,
                    "p50_ms": 0.0,
                    "p95_ms": 0.0,
                    "p99_ms": 0.0,
                    "max_ms": 0.0,
                    "total_ms": 0.0,
                }
                for p in PHASES
            },
            "dominant_counts": {},
            "gt100_by_dominant": {},
            "top_slowest_frames": [],
        }

    frame_vals = [r.frame_ms for r in rows]
    work_vals = [r.work_ms for r in rows]

    idle_gap_frames = sum(1 for r in rows if r.idle_gap)
    active_interval_sum = 0.0
    active_interval_count = 0
    jitter_sum = 0.0
    jitter_count = 0
    prev_active: Optional[float] = None
    for r in rows:
        if not r.idle_gap and r.interval_ms > 0.0:
            active_interval_sum += r.interval_ms
            active_interval_count += 1
            if prev_active is not None:
                jitter_sum += abs(r.interval_ms - prev_active)
                jitter_count += 1
            prev_active = r.interval_ms
        elif r.idle_gap:
            prev_active = None

    frame_stats = _series_stats(frame_vals)
    work_stats = _series_stats(work_vals)
    if active_interval_count > 0 and active_interval_sum > 0.0:
        fps = 1000.0 * active_interval_count / active_interval_sum
    elif frame_stats["avg"] > 0.0:
        fps = 1000.0 / frame_stats["avg"]
    else:
        fps = 0.0

    lfill_frames = sum(1 for r in rows if r.lightmap_filled_layers > 0)
    lfill_layers = sum(r.lightmap_filled_layers for r in rows)
    cache_frames = sum(1 for r in rows if r.draw_cache_rebuilt)

    phases_summary = {}
    for p in PHASES:
        vals = sorted(r.phases_ms[p] for r in rows)
        phases_summary[p] = {
            "avg_ms": sum(vals) / n,
            "p50_ms": percentile_sorted(vals, 0.50),
            "p95_ms": percentile_sorted(vals, 0.95),
            "p99_ms": percentile_sorted(vals, 0.99),
            "max_ms": vals[-1],
            "total_ms": sum(vals),
        }

    dom_counts: Dict[str, int] = defaultdict(int)
    gt100_dom: Dict[str, Dict[str, float]] = {}
    for r in rows:
        dom_counts[r.dominant_phase] += 1
        if r.frame_ms > 100.0:
            bucket = gt100_dom.setdefault(
                r.dominant_phase, {"count": 0, "total_ms": 0.0, "max_ms": 0.0}
            )
            bucket["count"] += 1
            bucket["total_ms"] += r.frame_ms
            if r.frame_ms > bucket["max_ms"]:
                bucket["max_ms"] = r.frame_ms

    top_rows = sorted(
        rows, key=lambda r: (-r.frame_ms, r.frame_idx)
    )[:max(0, top_n)]

    return {
        "total_frames": n,
        "active_frames": n - idle_gap_frames,
        "idle_gap_frames": idle_gap_frames,
        "active_elapsed_ms": active_interval_sum,
        "fps": fps,
        "jitter_ms": (jitter_sum / jitter_count) if jitter_count > 0 else 0.0,
        "frame_ms": frame_stats,
        "work_ms": work_stats,
        "stalls": {
            "gt33": sum(1 for v in frame_vals if v > 33.0),
            "gt50": sum(1 for v in frame_vals if v > 50.0),
            "gt100": sum(1 for v in frame_vals if v > 100.0),
            "gt100_work": sum(1 for v in work_vals if v > 100.0),
        },
        "lightmap_fill_frames": lfill_frames,
        "lightmap_fill_ratio": lfill_frames / n,
        "lightmap_filled_layers_total": lfill_layers,
        "draw_cache_rebuild_frames": cache_frames,
        "draw_cache_rebuild_ratio": cache_frames / n,
        "phases": phases_summary,
        "dominant_counts": dict(sorted(dom_counts.items())),
        "gt100_by_dominant": dict(
            sorted(
                gt100_dom.items(),
                key=lambda kv: (-kv[1]["count"], -kv[1]["max_ms"]),
            )
        ),
        "top_slowest_frames": [_row_top_dict(r) for r in top_rows],
    }


def find_in_world_start_idx(rows: Sequence[FrameRow]) -> int:
    for idx, row in enumerate(rows):
        if (
            row.phases_ms["draw_terrain"] > 0.0 or
            row.phases_ms["sim_turn"] > 0.0
        ):
            return idx
    return len(rows)


def split_cold_and_steady_state(
    rows: Sequence[FrameRow], top_n: int = 10
) -> Dict[str, object]:
    start_idx = find_in_world_start_idx(rows)
    has_in_world = start_idx < len(rows)
    cold_first = _row_top_dict(rows[start_idx]) if has_in_world else None
    in_world_rows = rows[start_idx:] if has_in_world else ()
    steady_rows = rows[start_idx + 1:] if has_in_world else ()
    return {
        "in_world_start_idx": start_idx if has_in_world else None,
        "cold_first_frame": cold_first,
        "in_world_summary": summarize_frames(in_world_rows, top_n=top_n),
        "steady_state_summary": summarize_frames(steady_rows, top_n=top_n),
    }


def parse_slow_turn_log(path: Path) -> Dict[str, object]:
    slow_groups: Dict[str, List[Dict[str, float]]] = defaultdict(list)
    periodic_lines: List[str] = []
    with Path(path).open(encoding="utf-8", errors="replace") as stream:
        for line in stream:
            p_match = PROFILER_LOG_RE.search(line)
            if p_match:
                periodic_lines.append(p_match.group(1).strip())
                continue
            s_match = SLOW_LINE_RE.search(line)
            if not s_match:
                continue
            label = " ".join(s_match.group(1).split())
            payload = s_match.group(2)
            metrics = {k: float(v) for k, v in KV_FLOAT_RE.findall(payload)}
            if metrics:
                slow_groups[label].append(metrics)

    aggregated: Dict[str, object] = {}
    sub_sources: List[Dict[str, object]] = []
    for label, entries in sorted(slow_groups.items()):
        totals = [e.get("total_ms", e.get("ms", 0.0)) for e in entries]
        sub_agg: Dict[str, Dict[str, float]] = {}
        keys = sorted(
            {
                k
                for e in entries
                for k in e.keys()
                if k not in ("total_ms", "ms")
            }
        )
        for key in keys:
            vals = [e.get(key, 0.0) for e in entries]
            sub_agg[key] = {
                "avg_ms": sum(vals) / len(vals),
                "max_ms": max(vals),
                "total_ms": sum(vals),
            }
            sub_sources.append(
                {
                    "label": label,
                    "sub_phase": key,
                    "count": len(entries),
                    "total_ms": sum(vals),
                    "max_ms": max(vals),
                    "avg_ms": sum(vals) / len(vals),
                }
            )
        if not keys:
            key_name = "ms" if any("ms" in e for e in entries) else "total_ms"
            sub_sources.append(
                {
                    "label": label,
                    "sub_phase": key_name,
                    "count": len(entries),
                    "total_ms": sum(totals),
                    "max_ms": max(totals),
                    "avg_ms": sum(totals) / len(totals),
                }
            )
        aggregated[label] = {
            "count": len(entries),
            "gt100_count": sum(1 for t in totals if t > 100.0),
            "avg_ms": sum(totals) / len(totals),
            "max_ms": max(totals),
            "total_ms": sum(totals),
            "sub_metrics": sub_agg,
        }

    sub_sources.sort(
        key=lambda item: (-float(item["max_ms"]), -float(item["total_ms"]))
    )
    return {
        "slow_events": aggregated,
        "top_sub_sources": sub_sources[:15],
        "periodic_summaries": periodic_lines,
    }


def compare_summaries(
    base: Dict[str, object], cand: Dict[str, object]
) -> List[Dict[str, object]]:
    b_fm = base["frame_ms"]
    c_fm = cand["frame_ms"]
    b_wm = base["work_ms"]
    c_wm = cand["work_ms"]
    b_st = base["stalls"]
    c_st = cand["stalls"]
    rows = [
        ("fps", base["fps"], cand["fps"], "fps"),
        ("frame_avg_ms", b_fm["avg"], c_fm["avg"], "ms"),
        ("frame_p95_ms", b_fm["p95"], c_fm["p95"], "ms"),
        ("frame_p99_ms", b_fm["p99"], c_fm["p99"], "ms"),
        ("frame_max_ms", b_fm["max"], c_fm["max"], "ms"),
        ("work_avg_ms", b_wm["avg"], c_wm["avg"], "ms"),
        ("work_p95_ms", b_wm["p95"], c_wm["p95"], "ms"),
        ("jitter_ms", base["jitter_ms"], cand["jitter_ms"], "ms"),
        ("stalls_gt33", float(b_st["gt33"]), float(c_st["gt33"]), "cnt"),
        ("stalls_gt50", float(b_st["gt50"]), float(c_st["gt50"]), "cnt"),
        ("stalls_gt100", float(b_st["gt100"]), float(c_st["gt100"]), "cnt"),
        (
            "lightmap_fill_pct",
            100.0 * float(base["lightmap_fill_ratio"]),
            100.0 * float(cand["lightmap_fill_ratio"]),
            "%",
        ),
        (
            "draw_cache_rebuild_pct",
            100.0 * float(base["draw_cache_rebuild_ratio"]),
            100.0 * float(cand["draw_cache_rebuild_ratio"]),
            "%",
        ),
    ]
    result = []
    for metric, bv, cv, unit in rows:
        delta = float(cv) - float(bv)
        pct = (delta / float(bv) * 100.0) if float(bv) != 0.0 else 0.0
        result.append(
            {
                "metric": metric,
                "baseline": bv,
                "candidate": cv,
                "delta": delta,
                "delta_pct": pct,
                "unit": unit,
            }
        )
    return result


def _format_summary_markdown(
    summary: Dict[str, object], log_data: Optional[Dict[str, object]]
) -> str:
    fm = summary["frame_ms"]
    wm = summary["work_ms"]
    st = summary["stalls"]
    lines = [
        "### Frame Profile Summary",
        "",
        (
            f"- Frames: **{summary['total_frames']}** "
            f"(active: {summary['active_frames']}, "
            f"idle gaps >=250ms: {summary['idle_gap_frames']}, "
            f"active FPS: **{summary['fps']:.2f}**)"
        ),
        (
            f"- Frame ms: avg={fm['avg']:.2f}, p50={fm['p50']:.2f}, "
            f"p95=**{fm['p95']:.2f}**, p99={fm['p99']:.2f}, "
            f"max={fm['max']:.2f}, jitter={summary['jitter_ms']:.2f}"
        ),
        (
            f"- Work ms (excl. present): avg={wm['avg']:.2f}, "
            f"p95={wm['p95']:.2f}, p99={wm['p99']:.2f}, max={wm['max']:.2f}"
        ),
        (
            f"- Stalls: >33ms={st['gt33']}, >50ms={st['gt50']}, "
            f">100ms={st['gt100']} (work >100ms={st['gt100_work']})"
        ),
        (
            f"- Caches: lightmap fill={summary['lightmap_fill_frames']}/"
            f"{summary['total_frames']} "
            f"({100.0 * summary['lightmap_fill_ratio']:.1f}%, "
            f"layers={summary['lightmap_filled_layers_total']}), "
            f"draw cache rebuild={summary['draw_cache_rebuild_frames']}/"
            f"{summary['total_frames']} "
            f"({100.0 * summary['draw_cache_rebuild_ratio']:.1f}%)"
        ),
        "",
        "#### Phase Breakdown (ms)",
        "",
        "| Phase | Avg ms | P95 ms | Max ms | Total ms |",
        "| --- | ---: | ---: | ---: | ---: |",
    ]
    for p, pstats in summary["phases"].items():
        lines.append(
            f"| `{p}` | {pstats['avg_ms']:.3f} | {pstats['p95_ms']:.3f} | "
            f"{pstats['max_ms']:.3f} | {pstats['total_ms']:.2f} |"
        )
    lines.extend(["", "#### Slowest Frames Top N", ""])
    lines.append(
        "| Rank | Frame # | frame_ms | work_ms | Dominant | "
        "Top Sub-Phases | lfill / cache |"
    )
    lines.append("| ---: | ---: | ---: | ---: | --- | --- | --- |")
    for rank, row in enumerate(summary["top_slowest_frames"], 1):
        ph = row["phases_ms"]
        ranked_phases = sorted(ph.items(), key=lambda kv: -kv[1])[:3]
        sub_txt = ", ".join(
            f"{k}={v:.1f}" for k, v in ranked_phases if v > 0.0
        ) or "-"
        lines.append(
            f"| {rank} | {row['frame_idx']} | {row['frame_ms']:.2f} | "
            f"{row['work_ms']:.2f} | `{row['dominant_phase']}` | "
            f"{sub_txt} | {row['lightmap_filled_layers']} / "
            f"{int(row['draw_cache_rebuilt'])} |"
        )
    if log_data and log_data["slow_events"]:
        lines.extend(["", "#### CCB_SLOW_TURN_MS Log Correlation", ""])
        lines.append("| Label | Count | >100ms | Avg ms | Max ms | Total ms |")
        lines.append("| --- | ---: | ---: | ---: | ---: | ---: |")
        for label, ev in log_data["slow_events"].items():
            lines.append(
                f"| `{label}` | {ev['count']} | {ev['gt100_count']} | "
                f"{ev['avg_ms']:.2f} | {ev['max_ms']:.2f} | "
                f"{ev['total_ms']:.2f} |"
            )
    return "\n".join(lines)


def _format_compare_markdown(delta_rows: Sequence[Dict[str, object]]) -> str:
    lines = [
        "### Baseline vs Candidate Comparison",
        "",
        "| Metric | Baseline | Candidate | Delta | Delta % |",
        "| --- | ---: | ---: | ---: | ---: |",
    ]
    for r in delta_rows:
        lines.append(
            f"| `{r['metric']}` | {r['baseline']:.3f} | "
            f"{r['candidate']:.3f} | {r['delta']:+.3f} | "
            f"{r['delta_pct']:+.1f}% |"
        )
    return "\n".join(lines)


def build_arg_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "csv_path", nargs="?", help="Path to CCB_FRAME_PROFILE CSV file"
    )
    parser.add_argument(
        "--log", type=Path, help="Optional debug.log with CCB_SLOW_TURN_MS"
    )
    parser.add_argument(
        "--top", type=int, default=10, help="Number of slowest frames to list"
    )
    parser.add_argument(
        "--compare",
        nargs=2,
        metavar=("BASELINE_CSV", "CANDIDATE_CSV"),
        type=Path,
        help="Compare two CCB_FRAME_PROFILE CSV files",
    )
    parser.add_argument(
        "--markdown", action="store_true", help="Render report as Markdown"
    )
    parser.add_argument(
        "--json", action="store_true", help="Emit structured JSON output"
    )
    parser.add_argument(
        "--split-cold-first-frame",
        action="store_true",
        help="Include separate cold_first_frame and steady_state_summary",
    )
    return parser


def main(argv: Optional[Sequence[str]] = None) -> int:
    args = build_arg_parser().parse_args(argv)
    if args.compare:
        base_summary = summarize_frames(
            read_frame_csv(args.compare[0]), top_n=args.top
        )
        cand_summary = summarize_frames(
            read_frame_csv(args.compare[1]), top_n=args.top
        )
        diffs = compare_summaries(base_summary, cand_summary)
        if args.json:
            payload = {
                "baseline": base_summary,
                "candidate": cand_summary,
                "deltas": diffs,
            }
            print(json.dumps(payload, indent=2))
        else:
            print(_format_compare_markdown(diffs))
        return 0

    if not args.csv_path:
        build_arg_parser().print_help(sys.stderr)
        return 2

    rows = read_frame_csv(Path(args.csv_path))
    summary = summarize_frames(rows, top_n=args.top)
    split_data = (
        split_cold_and_steady_state(rows, top_n=args.top)
        if args.split_cold_first_frame
        else None
    )
    log_data = parse_slow_turn_log(args.log) if args.log else None
    if args.json:
        payload = dict(summary)
        if split_data is not None:
            payload.update(split_data)
        if log_data is not None:
            payload["log_correlation"] = log_data
        print(json.dumps(payload, indent=2))
    else:
        print(_format_summary_markdown(summary, log_data))
        if split_data is not None:
            cold = split_data["cold_first_frame"]
            print("")
            print("### Cold First In-World Frame")
            if cold is None:
                print("- None detected")
            else:
                ph = cold["phases_ms"]
                print(
                    f"- frame_idx={cold['frame_idx']}, "
                    f"frame_ms={cold['frame_ms']:.2f}, "
                    f"work_ms={cold['work_ms']:.2f}, "
                    f"lighting={ph['draw_lighting']:.2f}, "
                    f"sidebar={ph['draw_sidebar_ui']:.2f}, "
                    f"present={ph['present']:.2f}"
                )
            print("")
            print("### Steady-State Summary (Excl. Cold First Frame)")
            print(
                _format_summary_markdown(
                    split_data["steady_state_summary"], None
                )
            )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
