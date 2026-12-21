#!/usr/bin/env python3
"""Unit tests for tools/perf/screenshot_diff.py."""

from __future__ import annotations

from pathlib import Path
import tempfile
import unittest

import screenshot_diff


class ScreenshotDiffTest(unittest.TestCase):
    def test_identical_pngs_pass_with_zero_diff(self) -> None:
        rgba = bytes(
            [
                10, 20, 30, 255,
                40, 50, 60, 255,
                70, 80, 90, 255,
                100, 110, 120, 255,
            ]
        )
        png = screenshot_diff.encode_png_rgba(2, 2, rgba)
        with tempfile.TemporaryDirectory() as td:
            p1 = Path(td) / "a.png"
            p2 = Path(td) / "b.png"
            p1.write_bytes(png)
            p2.write_bytes(png)
            res = screenshot_diff.compare_pngs(p1, p2)
            self.assertTrue(res["identical"])
            self.assertEqual(res["diff_pixels"], 0)
            self.assertEqual(res["max_channel_delta"], 0)
            self.assertEqual(res["diff_ratio"], 0.0)

    def test_single_pixel_diff_detected_and_diff_png_written(self) -> None:
        base = bytearray([10, 20, 30, 255] * 4)
        cand = bytearray(base)
        cand[4] = 25  # +15 red on pixel (1,0)
        with tempfile.TemporaryDirectory() as td:
            d1 = Path(td) / "base"
            d2 = Path(td) / "cand"
            dd = Path(td) / "diff"
            d1.mkdir()
            d2.mkdir()
            (d1 / "scene.png").write_bytes(
                screenshot_diff.encode_png_rgba(2, 2, bytes(base))
            )
            (d2 / "scene.png").write_bytes(
                screenshot_diff.encode_png_rgba(2, 2, bytes(cand))
            )

            strict = screenshot_diff.compare_directories(d1, d2, diff_dir=dd)
            self.assertFalse(strict["ok"])
            case = strict["cases"]["scene.png"]
            self.assertFalse(case["identical"])
            self.assertEqual(case["diff_pixels"], 1)
            self.assertEqual(case["max_channel_delta"], 15)
            self.assertTrue((dd / "diff_scene.png").is_file())

            tolerant = screenshot_diff.compare_directories(
                d1, d2, channel_tolerance=15
            )
            self.assertTrue(tolerant["ok"])

    def test_size_mismatch_fails(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            p1 = Path(td) / "a.png"
            p2 = Path(td) / "b.png"
            p1.write_bytes(screenshot_diff.encode_png_rgba(2, 2, bytes(16)))
            p2.write_bytes(screenshot_diff.encode_png_rgba(3, 2, bytes(24)))
            res = screenshot_diff.compare_pngs(p1, p2)
            self.assertFalse(res["size_match"])
            self.assertFalse(res["identical"])


if __name__ == "__main__":
    unittest.main()
