import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

from analyze_frame_profile import (
    REQUIRED_COLUMNS,
    compare_summaries,
    find_in_world_start_idx,
    parse_slow_turn_log,
    read_frame_csv,
    split_cold_and_steady_state,
    summarize_frames,
)


def _csv_row(
    idx: int,
    ts_ms: int,
    interval_ms: float,
    frame_ms: float,
    work_ms: float,
    idle_sleep_ms: float = 0.0,
    idle_gap: int = 0,
    phases: dict = None,
    lfill_layers: int = 0,
    cache_rebuilt: int = 0,
    dominant: str = "draw_terrain",
) -> str:
    skip_cols = ("interval_ms", "frame_ms", "work_ms", "idle_sleep_ms")
    p = {
        col: 0.0
        for col in REQUIRED_COLUMNS
        if col.endswith("_ms") and col not in skip_cols
    }
    if phases:
        p.update(phases)
    vals = [
        str(idx),
        str(ts_ms),
        f"{interval_ms:.3f}",
        f"{frame_ms:.3f}",
        f"{work_ms:.3f}",
        f"{idle_sleep_ms:.3f}",
        str(idle_gap),
        f"{p['input_poll_ms']:.3f}",
        f"{p['sim_turn_ms']:.3f}",
        f"{p['save_io_ms']:.3f}",
        f"{p['map_shift_gen_ms']:.3f}",
        f"{p['draw_cache_rebuild_ms']:.3f}",
        f"{p['draw_terrain_ms']:.3f}",
        f"{p['draw_entities_ms']:.3f}",
        f"{p['draw_lightmap_fill_ms']:.3f}",
        f"{p['draw_lighting_ms']:.3f}",
        f"{p['draw_sidebar_ui_ms']:.3f}",
        f"{p['present_ms']:.3f}",
        str(lfill_layers),
        str(cache_rebuilt),
        dominant,
    ]
    return ",".join(vals)


class AnalyzeFrameProfileTests(unittest.TestCase):
    def _write_temp_csv(self, lines):
        tmp = tempfile.NamedTemporaryFile(
            "w", suffix=".csv", delete=False, encoding="utf-8"
        )
        tmp.write(",".join(REQUIRED_COLUMNS) + "\n")
        for line in lines:
            tmp.write(line + "\n")
        tmp.close()
        self.addCleanup(lambda: Path(tmp.name).unlink(missing_ok=True))
        return Path(tmp.name)

    def test_summary_idle_gaps_top_ranking_and_cache_ratios(self):
        csv_path = self._write_temp_csv(
            [
                _csv_row(
                    1, 1000, 0.0, 12.0, 8.0,
                    phases={"draw_terrain_ms": 8.0, "present_ms": 4.0},
                    lfill_layers=2, cache_rebuilt=1,
                ),
                _csv_row(
                    2, 1016, 16.0, 14.0, 10.0,
                    phases={"draw_terrain_ms": 10.0, "present_ms": 4.0},
                ),
                _csv_row(
                    3, 1034, 18.0, 42.0, 39.0,
                    phases={"sim_turn_ms": 35.0, "present_ms": 3.0},
                    dominant="sim_turn",
                ),
                _csv_row(
                    4, 1500, 466.0, 130.0, 125.0,
                    idle_sleep_ms=330.0, idle_gap=1,
                    phases={
                        "sim_turn_ms": 120.0,
                        "save_io_ms": 95.0,
                        "present_ms": 5.0,
                    },
                    dominant="save_io",
                ),
                _csv_row(
                    5, 1516, 16.0, 16.0, 11.0,
                    phases={"draw_terrain_ms": 11.0, "present_ms": 5.0},
                ),
            ]
        )
        rows = read_frame_csv(csv_path)
        self.assertEqual(len(rows), 5)

        summary = summarize_frames(rows, top_n=3)
        self.assertEqual(summary["total_frames"], 5)
        self.assertEqual(summary["idle_gap_frames"], 1)
        self.assertEqual(summary["active_frames"], 4)
        self.assertAlmostEqual(summary["fps"], 3000.0 / 50.0, places=3)
        self.assertAlmostEqual(summary["jitter_ms"], 2.0, places=3)
        self.assertEqual(summary["stalls"]["gt33"], 2)
        self.assertEqual(summary["stalls"]["gt50"], 1)
        self.assertEqual(summary["stalls"]["gt100"], 1)
        self.assertEqual(summary["lightmap_fill_frames"], 1)
        self.assertEqual(summary["draw_cache_rebuild_frames"], 1)

        top = summary["top_slowest_frames"]
        self.assertEqual([t["frame_idx"] for t in top], [4, 3, 5])
        self.assertEqual(top[0]["dominant_phase"], "save_io")
        self.assertIn("save_io", summary["gt100_by_dominant"])

    def test_log_correlation_and_compare(self):
        tmp_log = tempfile.NamedTemporaryFile(
            "w", suffix=".log", delete=False, encoding="utf-8"
        )
        tmp_log.write(
            "WARNING : slow turn_prefix: total_ms=112.50 "
            "on_turn_ms=10.0 autosave_ms=98.5 reclaim_ms=2.0 other_ms=2.0\n"
            "WARNING : slow turn_suffix: total_ms=85.00 "
            "monmove_ms=60.0 veh_ms=15.0\n"
            "WARNING : slow update_map_detail: total_ms=140.00 "
            "shift_ms=50.0 entities_ms=30.0 spawn_ms=45.0\n"
            "WARNING : slow overmap_get: om=(0,1) ms=185.00\n"
            "INFO : frame_profiler[10s]: n=600 fps=60.00 "
            "avg=16.50ms p95=17.20ms\n"
        )
        tmp_log.close()
        self.addCleanup(lambda: Path(tmp_log.name).unlink(missing_ok=True))

        log_summary = parse_slow_turn_log(Path(tmp_log.name))
        self.assertIn("slow turn_prefix", log_summary["slow_events"])
        tp = log_summary["slow_events"]["slow turn_prefix"]
        self.assertEqual(tp["gt100_count"], 1)
        om = log_summary["slow_events"]["slow overmap_get"]
        self.assertEqual(om["gt100_count"], 1)
        self.assertAlmostEqual(om["max_ms"], 185.0)
        self.assertEqual(len(log_summary["periodic_summaries"]), 1)
        top_sub = log_summary["top_sub_sources"][0]
        self.assertEqual(top_sub["label"], "slow overmap_get")
        self.assertEqual(top_sub["sub_phase"], "ms")
        turn_prefix_subs = [
            s
            for s in log_summary["top_sub_sources"]
            if s["label"] == "slow turn_prefix"
        ]
        self.assertEqual(turn_prefix_subs[0]["sub_phase"], "autosave_ms")

        base_csv = self._write_temp_csv(
            [
                _csv_row(1, 1000, 0.0, 25.0, 20.0, lfill_layers=1),
                _csv_row(2, 1025, 25.0, 120.0, 115.0, lfill_layers=1),
            ]
        )
        cand_csv = self._write_temp_csv(
            [
                _csv_row(1, 1000, 0.0, 16.0, 10.0, lfill_layers=0),
                _csv_row(2, 1016, 16.0, 16.0, 10.0, lfill_layers=0),
            ]
        )
        base_s = summarize_frames(read_frame_csv(base_csv))
        cand_s = summarize_frames(read_frame_csv(cand_csv))
        deltas = {d["metric"]: d for d in compare_summaries(base_s, cand_s)}
        self.assertAlmostEqual(
            deltas["frame_max_ms"]["delta"], -104.0, places=3
        )
        self.assertEqual(deltas["stalls_gt100"]["delta"], -1.0)

        script = Path(__file__).resolve().parent / "analyze_frame_profile.py"
        proc = subprocess.run(
            [
                sys.executable,
                str(script),
                str(cand_csv),
                "--log",
                tmp_log.name,
                "--json",
            ],
            capture_output=True,
            text=True,
            check=True,
        )
        parsed = json.loads(proc.stdout)
        self.assertEqual(parsed["total_frames"], 2)
        self.assertIn("log_correlation", parsed)

    def test_missing_columns_raises(self):
        tmp = tempfile.NamedTemporaryFile(
            "w", suffix=".csv", delete=False, encoding="utf-8"
        )
        tmp.write("frame_idx,frame_ms\n1,10.0\n")
        tmp.close()
        self.addCleanup(lambda: Path(tmp.name).unlink(missing_ok=True))
        with self.assertRaisesRegex(ValueError, "missing required columns"):
            read_frame_csv(Path(tmp.name))

    def test_split_cold_and_steady_state(self):
        menu_only = read_frame_csv(
            self._write_temp_csv(
                [
                    _csv_row(
                        1, 1000, 0.0, 2.0, 0.0, phases={"present_ms": 2.0}
                    ),
                ]
            )
        )
        self.assertEqual(find_in_world_start_idx(menu_only), 1)
        menu_split = split_cold_and_steady_state(menu_only)
        self.assertIsNone(menu_split["in_world_start_idx"])
        self.assertIsNone(menu_split["cold_first_frame"])
        self.assertEqual(menu_split["steady_state_summary"]["total_frames"], 0)

        mixed_csv = self._write_temp_csv(
            [
                _csv_row(1, 1000, 0.0, 2.0, 0.0, phases={"present_ms": 2.0}),
                _csv_row(2, 1002, 2.0, 2.0, 0.0, phases={"present_ms": 2.0}),
                _csv_row(
                    3,
                    1124,
                    122.0,
                    124.0,
                    104.0,
                    phases={
                        "draw_terrain_ms": 4.0,
                        "draw_lighting_ms": 74.0,
                        "draw_sidebar_ui_ms": 26.0,
                        "present_ms": 20.0,
                    },
                    dominant="draw_lighting",
                ),
                _csv_row(
                    4,
                    1144,
                    20.0,
                    20.0,
                    4.0,
                    phases={
                        "draw_terrain_ms": 3.0,
                        "draw_sidebar_ui_ms": 1.0,
                        "present_ms": 16.0,
                    },
                ),
                _csv_row(
                    5,
                    1160,
                    16.0,
                    16.0,
                    5.0,
                    phases={"draw_terrain_ms": 4.0, "present_ms": 11.0},
                ),
            ]
        )
        rows = read_frame_csv(mixed_csv)
        self.assertEqual(find_in_world_start_idx(rows), 2)
        split = split_cold_and_steady_state(rows)
        self.assertEqual(split["in_world_start_idx"], 2)
        self.assertEqual(split["cold_first_frame"]["frame_idx"], 3)
        self.assertEqual(split["in_world_summary"]["total_frames"], 3)
        self.assertEqual(split["in_world_summary"]["stalls"]["gt100_work"], 1)
        steady = split["steady_state_summary"]
        self.assertEqual(steady["total_frames"], 2)
        self.assertEqual(steady["stalls"]["gt100_work"], 0)
        self.assertAlmostEqual(steady["work_ms"]["max"], 5.0, places=3)

        script = Path(__file__).resolve().parent / "analyze_frame_profile.py"
        proc = subprocess.run(
            [
                sys.executable,
                str(script),
                str(mixed_csv),
                "--split-cold-first-frame",
                "--json",
            ],
            capture_output=True,
            text=True,
            check=True,
        )
        parsed = json.loads(proc.stdout)
        self.assertEqual(parsed["cold_first_frame"]["frame_idx"], 3)
        self.assertEqual(parsed["steady_state_summary"]["total_frames"], 2)


if __name__ == "__main__":
    unittest.main()
