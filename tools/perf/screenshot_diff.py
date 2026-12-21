#!/usr/bin/env python3
"""Visual regression screenshot capture (dev_bridge) and PNG pixel diff."""

from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import struct
import sys
import time
from typing import Any
import zlib

PNG_SIGNATURE = b"\x89PNG\r\n\x1a\n"


def _paeth(a: int, b: int, c: int) -> int:
    p = a + b - c
    pa = abs(p - a)
    pb = abs(p - b)
    pc = abs(p - c)
    if pa <= pb and pa <= pc:
        return a
    if pb <= pc:
        return b
    return c


def decode_png_rgba(path: Path) -> tuple[int, int, bytes]:
    """Decode 8-bit non-interlaced PNG (RGB/RGBA/Gray/GrayA) into RGBA."""
    data = path.read_bytes()
    if len(data) < 8 or data[:8] != PNG_SIGNATURE:
        raise ValueError(f"Not a valid PNG file: {path}")
    pos = 8
    width = height = bit_depth = color_type = interlace = 0
    idat = bytearray()
    while pos + 8 <= len(data):
        length, ctype = struct.unpack_from(">I4s", data, pos)
        pos += 8
        end = pos + length
        chunk = data[pos:end]
        pos += length + 4  # skip CRC
        if ctype == b"IHDR":
            ihdr_vals = struct.unpack(">IIBBBBB", chunk)
            (
                width, height, bit_depth, color_type,
                _comp, _filt, interlace,
            ) = ihdr_vals
        elif ctype == b"IDAT":
            idat.extend(chunk)
        elif ctype == b"IEND":
            break
    if width <= 0 or height <= 0:
        raise ValueError(f"Invalid PNG dimensions in {path}")
    if bit_depth != 8 or interlace != 0:
        raise ValueError(
            f"Unsupported PNG format in {path}: "
            f"bit_depth={bit_depth} interlace={interlace}"
        )
    channels_by_type = {0: 1, 2: 3, 4: 2, 6: 4}
    if color_type not in channels_by_type:
        raise ValueError(f"Unsupported PNG color_type={color_type} in {path}")
    bpp = channels_by_type[color_type]
    stride = width * bpp
    raw = zlib.decompress(bytes(idat))
    expected = height * (1 + stride)
    if len(raw) < expected:
        raise ValueError(
            f"Truncated PNG IDAT in {path}: got {len(raw)}, "
            f"expected {expected}"
        )

    prev = bytearray(stride)
    out = bytearray(width * height * 4)
    in_pos = 0
    out_pos = 0
    for _y in range(height):
        ftype = raw[in_pos]
        in_pos += 1
        row_end = in_pos + stride
        row = bytearray(raw[in_pos:row_end])
        in_pos += stride
        if ftype == 1:  # Sub
            for i in range(bpp, stride):
                row[i] = (row[i] + row[i - bpp]) & 0xFF
        elif ftype == 2:  # Up
            for i in range(stride):
                row[i] = (row[i] + prev[i]) & 0xFF
        elif ftype == 3:  # Average
            for i in range(stride):
                a = row[i - bpp] if i >= bpp else 0
                row[i] = (row[i] + ((a + prev[i]) >> 1)) & 0xFF
        elif ftype == 4:  # Paeth
            for i in range(stride):
                a = row[i - bpp] if i >= bpp else 0
                b = prev[i]
                c = prev[i - bpp] if i >= bpp else 0
                row[i] = (row[i] + _paeth(a, b, c)) & 0xFF
        elif ftype != 0:
            raise ValueError(f"Unknown PNG filter type {ftype} in {path}")

        if bpp == 4:
            out_end = out_pos + stride
            out[out_pos:out_end] = row
            out_pos += stride
        elif bpp == 3:
            for x in range(0, stride, 3):
                out[out_pos] = row[x]
                out[out_pos + 1] = row[x + 1]
                out[out_pos + 2] = row[x + 2]
                out[out_pos + 3] = 255
                out_pos += 4
        elif bpp == 2:
            for x in range(0, stride, 2):
                v = row[x]
                out[out_pos] = v
                out[out_pos + 1] = v
                out[out_pos + 2] = v
                out[out_pos + 3] = row[x + 1]
                out_pos += 4
        else:
            for x in range(stride):
                v = row[x]
                out[out_pos] = v
                out[out_pos + 1] = v
                out[out_pos + 2] = v
                out[out_pos + 3] = 255
                out_pos += 4
        prev = row

    return width, height, bytes(out)


def encode_png_rgba(width: int, height: int, rgba: bytes) -> bytes:
    """Encode RGBA bytes as an 8-bit PNG (used by tests and diff images)."""
    def chunk(ctype: bytes, payload: bytes) -> bytes:
        crc = zlib.crc32(ctype + payload) & 0xFFFFFFFF
        return (
            struct.pack(">I", len(payload)) + ctype + payload +
            struct.pack(">I", crc)
        )

    ihdr = struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)
    stride = width * 4
    scanlines = bytearray()
    for y in range(height):
        scanlines.append(0)
        start = y * stride
        end = start + stride
        scanlines.extend(rgba[start:end])
    return (
        PNG_SIGNATURE +
        chunk(b"IHDR", ihdr) +
        chunk(b"IDAT", zlib.compress(bytes(scanlines), level=6)) +
        chunk(b"IEND", b"")
    )


def compare_pngs(
    baseline_path: Path,
    candidate_path: Path,
    *,
    channel_tolerance: int = 0,
    diff_out_path: Path | None = None,
) -> dict[str, Any]:
    """Compare two PNGs pixel-by-pixel and return diff metrics."""
    bw, bh, brgba = decode_png_rgba(baseline_path)
    cw, ch, crgba = decode_png_rgba(candidate_path)
    base_sha = hashlib.sha256(brgba).hexdigest()
    cand_sha = hashlib.sha256(crgba).hexdigest()
    if (bw, bh) != (cw, ch):
        return {
            "baseline": str(baseline_path),
            "candidate": str(candidate_path),
            "size_match": False,
            "baseline_size": [bw, bh],
            "candidate_size": [cw, ch],
            "identical": False,
            "diff_pixels": max(bw * bh, cw * ch),
            "total_pixels": max(bw * bh, cw * ch),
            "diff_ratio": 1.0,
            "max_channel_delta": 255,
            "mean_abs_delta": 255.0,
            "baseline_rgba_sha256": base_sha,
            "candidate_rgba_sha256": cand_sha,
        }
    total = bw * bh
    if brgba == crgba:
        return {
            "baseline": str(baseline_path),
            "candidate": str(candidate_path),
            "size_match": True,
            "size": [bw, bh],
            "identical": True,
            "diff_pixels": 0,
            "total_pixels": total,
            "diff_ratio": 0.0,
            "max_channel_delta": 0,
            "mean_abs_delta": 0.0,
            "baseline_rgba_sha256": base_sha,
            "candidate_rgba_sha256": cand_sha,
        }

    diff_pixels = 0
    max_delta = 0
    sum_delta = 0
    diff_buf = bytearray(len(brgba)) if diff_out_path is not None else None
    for i in range(0, len(brgba), 4):
        dr = abs(brgba[i] - crgba[i])
        dg = abs(brgba[i + 1] - crgba[i + 1])
        db = abs(brgba[i + 2] - crgba[i + 2])
        da = abs(brgba[i + 3] - crgba[i + 3])
        md = max(dr, dg, db, da)
        if md > max_delta:
            max_delta = md
        sum_delta += dr + dg + db + da
        if md > channel_tolerance:
            diff_pixels += 1
            if diff_buf is not None:
                diff_buf[i] = 255
                diff_buf[i + 1] = 0
                diff_buf[i + 2] = 255
                diff_buf[i + 3] = 255
        elif diff_buf is not None:
            diff_buf[i] = brgba[i] // 3
            diff_buf[i + 1] = brgba[i + 1] // 3
            diff_buf[i + 2] = brgba[i + 2] // 3
            diff_buf[i + 3] = 255

    if diff_out_path is not None and diff_buf is not None:
        diff_out_path.parent.mkdir(parents=True, exist_ok=True)
        diff_out_path.write_bytes(encode_png_rgba(bw, bh, bytes(diff_buf)))

    return {
        "baseline": str(baseline_path),
        "candidate": str(candidate_path),
        "size_match": True,
        "size": [bw, bh],
        "identical": diff_pixels == 0 and max_delta == 0,
        "diff_pixels": diff_pixels,
        "total_pixels": total,
        "diff_ratio": diff_pixels / max(1, total),
        "max_channel_delta": max_delta,
        "mean_abs_delta": sum_delta / max(1, total * 4),
        "baseline_rgba_sha256": base_sha,
        "candidate_rgba_sha256": cand_sha,
    }


def compare_directories(
    baseline_dir: Path,
    candidate_dir: Path,
    *,
    channel_tolerance: int = 0,
    max_diff_ratio: float = 0.0,
    diff_dir: Path | None = None,
) -> dict[str, Any]:
    base_files = sorted(p.name for p in baseline_dir.glob("*.png"))
    cand_files = sorted(p.name for p in candidate_dir.glob("*.png"))
    missing = sorted(set(base_files) - set(cand_files))
    extra = sorted(set(cand_files) - set(base_files))
    results: dict[str, Any] = {}
    all_ok = len(missing) == 0 and len(base_files) > 0
    for name in sorted(set(base_files) & set(cand_files)):
        out_diff = (
            (diff_dir / f"diff_{name}") if diff_dir is not None else None
        )
        res = compare_pngs(
            baseline_dir / name,
            candidate_dir / name,
            channel_tolerance=channel_tolerance,
            diff_out_path=out_diff,
        )
        passed = res["size_match"] and res["diff_ratio"] <= max_diff_ratio
        res["passed"] = passed
        if not passed:
            all_ok = False
        results[name] = res
    return {
        "ok": all_ok,
        "baseline_dir": str(baseline_dir),
        "candidate_dir": str(candidate_dir),
        "missing": missing,
        "extra": extra,
        "cases": results,
    }


def _capture_scene_set(
    worktree: Path,
    binary: Path,
    out_dir: Path,
    fixture_dir: Path | None,
    world_name: str,
    seed: int = 424242,
) -> dict[str, Any]:
    bench_dir = worktree / "tools/perf/bench"
    if str(bench_dir) not in sys.path:
        sys.path.insert(0, str(bench_dir))
    import common  # type: ignore
    import make_fixture  # type: ignore

    out_dir.mkdir(parents=True, exist_ok=True)
    if fixture_dir is None:
        fixture_dir = out_dir / "_fixture"
    fixture_dir, world_name = make_fixture.create_base_fixture(
        worktree, binary, fixture_dir, seed=common.DEFAULT_SEED
    )

    base_opts = dict(common.DEFAULT_DESKTOP_OPTIONS)
    base_opts["ANIMATIONS"] = "false"
    base_opts["SMOOTH_CAMERA"] = "false"
    base_opts["SMOOTH_ENTITIES"] = "false"
    base_opts["SMOOTH_ZOOM"] = "false"
    base_opts["PIXEL_MINIMAP_BLINK"] = "0"
    base_opts["AUTOSAVE"] = "false"

    cases = [
        ("classic_day", {"LIGHTING_MODE": "classic"}, "day_outdoor"),
        ("smooth_day", {"LIGHTING_MODE": "smooth"}, "day_outdoor"),
        (
            "smooth_filtered_night",
            {"LIGHTING_MODE": "smooth_filtered"},
            "night_memory",
        ),
        (
            "vehicle_and_creatures",
            {"LIGHTING_MODE": "smooth"},
            "vehicle_creatures",
        ),
        ("weather_rain", {"LIGHTING_MODE": "smooth"}, "rain"),
        ("multi_z_view", {"LIGHTING_MODE": "smooth"}, "multi_z"),
    ]
    manifest: dict[str, Any] = {"world": world_name, "cases": {}}
    for case_name, extra_opts, mode in cases:
        opts = dict(base_opts)
        opts.update(extra_opts)
        ud = common.clone_fixture(
            fixture_dir, out_dir / "_ud", f"ud_{case_name}", opts
        )
        bc = common.BenchClient(
            worktree, binary, slow_ms=0.0, client_name="ccb-screenshot-diff"
        )
        png_path = (out_dir / f"{case_name}.png").resolve()
        try:
            bc.launch_and_connect(
                ud,
                world=world_name,
                extra_args=["--world", world_name, "--seed", str(seed)],
            )
            bc.enter_loaded_world()
            bc.client.call_tool(
                "ccb_debug_action",
                {"action": "clear_monsters", "radius": 60},
            )
            bc.client.call_tool("ccb_debug_action", {"action": "heal_all"})
            if mode == "day_outdoor":
                bc.client.call_tool(
                    "ccb_zeus_command",
                    {"action": "set_environment", "weather_id": "clear"},
                )
                bc.client.call_tool(
                    "ccb_send_keys",
                    {"keys": ["RIGHT", "RIGHT", "."], "wait_ms": 5000},
                )
            elif mode == "night_memory":
                bc.client.call_tool(
                    "ccb_send_keys",
                    {"keys": ["RIGHT", "RIGHT"], "wait_ms": 5000},
                )
                bc.client.call_tool(
                    "ccb_zeus_command",
                    {
                        "action": "set_environment",
                        "turn_delta": 50400,
                        "weather_id": "clear",
                    },
                )
                bc.client.call_tool(
                    "ccb_send_keys",
                    {"keys": ["LEFT", "."], "wait_ms": 5000},
                )
            elif mode == "vehicle_creatures":
                bc.client.call_tool(
                    "ccb_debug_action",
                    {"action": "teleport_rel", "dx": 15, "dy": 0, "dz": 0},
                )
                st = bc.client.call_tool(
                    "ccb_snapshot", {"radius": 1}
                )["player"]["pos_abs"]
                spawn_veh_lua = (
                    'local ccb = require("ccb"); local s = ccb.services; '
                    f'local p = s.coords.tripoint_abs_ms({st["x"] + 4}, '
                    f'{st["y"]}, {st["z"]}); '
                    's.vehicles.spawn('
                    's.types.id("vehicle_prototype", "humvee"), p, '
                    '{ status = 0, fuel_percent = 100, '
                    'rotation_degrees = 0 }); return "ok"'
                )
                bc.client.call_tool("ccb_eval_lua", {"code": spawn_veh_lua})
                bc.client.call_tool(
                    "ccb_debug_action",
                    {
                        "action": "spawn_monster",
                        "monster_id": "mon_zombie",
                        "dx": -2,
                        "dy": 1,
                    },
                )
                bc.client.call_tool(
                    "ccb_send_keys", {"keys": ["."], "wait_ms": 5000}
                )
            elif mode == "rain":
                bc.client.call_tool(
                    "ccb_debug_action",
                    {"action": "teleport_rel", "dx": 15, "dy": 0, "dz": 0},
                )
                bc.client.call_tool(
                    "ccb_zeus_command",
                    {"action": "set_environment", "weather_id": "rain"},
                )
                bc.client.call_tool(
                    "ccb_send_keys", {"keys": ["."], "wait_ms": 5000}
                )
            elif mode == "multi_z":
                bc.client.call_tool(
                    "ccb_debug_action",
                    {"action": "teleport_rel", "dx": 0, "dy": 0, "dz": 1},
                )
                bc.client.call_tool(
                    "ccb_send_keys", {"keys": ["."], "wait_ms": 5000}
                )
            time.sleep(0.15)
            shot = bc.client.call_tool(
                "ccb_screenshot", {"path": str(png_path)}
            )
            if not shot.get("ok") or not png_path.is_file():
                raise RuntimeError(
                    f"ccb_screenshot failed for {case_name}: {shot}"
                )
            w, h, rgba = decode_png_rgba(png_path)
            manifest["cases"][case_name] = {
                "path": str(png_path),
                "size": [w, h],
                "rgba_sha256": hashlib.sha256(rgba).hexdigest(),
            }
        finally:
            bc.close(graceful_quit=False)

    (out_dir / "manifest.json").write_text(
        json.dumps(manifest, indent=2), encoding="utf-8"
    )
    return manifest


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        description="CCB visual screenshot capture & pixel diff."
    )
    sub = parser.add_subparsers(dest="cmd", required=True)

    cap = sub.add_parser(
        "capture",
        help="Capture regression PNGs via dev_bridge ccb_screenshot.",
    )
    cap.add_argument("--worktree", type=Path, required=True)
    cap.add_argument("--binary", type=Path, required=True)
    cap.add_argument("--out-dir", type=Path, required=True)
    cap.add_argument("--fixture-dir", type=Path, default=None)
    cap.add_argument("--world", default="Longtown")
    cap.add_argument("--seed", type=int, default=424242)

    cmp_p = sub.add_parser(
        "compare", help="Compare two directories of PNG screenshots."
    )
    cmp_p.add_argument("baseline_dir", type=Path)
    cmp_p.add_argument("candidate_dir", type=Path)
    cmp_p.add_argument("--channel-tolerance", type=int, default=0)
    cmp_p.add_argument("--max-diff-ratio", type=float, default=0.0)
    cmp_p.add_argument("--diff-dir", type=Path, default=None)
    cmp_p.add_argument("--out-json", type=Path, default=None)

    args = parser.parse_args(argv)
    if args.cmd == "capture":
        fdir = args.fixture_dir.resolve() if args.fixture_dir else None
        manifest = _capture_scene_set(
            args.worktree.resolve(),
            args.binary.resolve(),
            args.out_dir.resolve(),
            fdir,
            args.world,
            seed=args.seed,
        )
        print(json.dumps(manifest, indent=2))
        return 0

    diff_dir = args.diff_dir.resolve() if args.diff_dir else None
    report = compare_directories(
        args.baseline_dir.resolve(),
        args.candidate_dir.resolve(),
        channel_tolerance=args.channel_tolerance,
        max_diff_ratio=args.max_diff_ratio,
        diff_dir=diff_dir,
    )
    if args.out_json is not None:
        args.out_json.parent.mkdir(parents=True, exist_ok=True)
        args.out_json.write_text(
            json.dumps(report, indent=2), encoding="utf-8"
        )
    print(json.dumps(report, indent=2))
    return 0 if report["ok"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
