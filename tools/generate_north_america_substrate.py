#!/usr/bin/env python3
"""Bake Canadian substrate/wetlands and North American agricultural cover.

Inputs and pinned GIS dependencies are documented in
data/raw/north_america_substrate.md. This tool requires no network access.
"""

import argparse
import json
from pathlib import Path

import numpy as np
import rasterio
from rasterio.features import rasterize
from rasterio.transform import from_origin
from rasterio.warp import Resampling, reproject

ROOT = Path(__file__).resolve().parents[1]
WEST, NORTH, STEP = -180, 84, 0.025
WIDTH, HEIGHT = 5280, 2920
TRANSFORM = from_origin(WEST, NORTH, STEP, STEP)
DEPTHS = [1, 2, 4, 8, 16, 32, 64, 128]


def grid(path, nodata=255, dtype="uint8", resampling=Resampling.nearest):
    result = np.full((HEIGHT, WIDTH), nodata, dtype=dtype)
    with rasterio.open(path) as source:
        reproject(rasterio.band(source, 1), result,
                  src_transform=source.transform, src_crs=source.crs,
                  src_nodata=source.nodata, dst_transform=TRANSFORM,
                  dst_crs="EPSG:4326", dst_nodata=nodata,
                  resampling=resampling, num_threads=6)
    return result


def encode(values, alphabet):
    rows = []
    for row in values:
        cuts = np.flatnonzero(np.r_[True, row[1:] != row[:-1], True])
        runs = []
        for start, end in zip(cuts, cuts[1:]):
            runs.extend([int(end - start), alphabet[int(row[start])]])
        rows.append(runs)
    header = {"version": 1, "west": WEST, "north": NORTH, "step": STEP,
              "width": WIDTH, "encoding": "rle"}
    lines = [json.dumps(header)[:-1] + ', "rows": [']
    lines.extend("  " + json.dumps(row, separators=(",", ":")) +
                 ("," if i + 1 < HEIGHT else "")
                 for i, row in enumerate(rows))
    return "\n".join(lines) + "\n]}\n"


def build(source):
    features = json.loads((source / "surficial-geology.geojson").read_text(
        encoding="utf-8"))["features"]
    # R = exposed rock, V = thin cover, T = till, L = lake/marine fines,
    # O = organic deposits, S = sand/gravel, X = other mapped land.
    units = {"R": 1, "Tv": 2, "Cv": 2, "GMv": 2,
             "Tb": 3, "Th": 3, "Tm": 3,
             "GLo": 4, "GMo": 4, "Lo": 4, "Mo": 4,
             "O": 5, "GFc": 6, "GFp": 6, "E": 6,
             "GLn": 6, "GMn": 6, "Ln": 6, "Mn": 6}
    shapes = [(f["geometry"], units.get(f["properties"]["label"], 7))
              for f in features if f["geometry"] and
              f["properties"]["label"] != "I"]
    geology = rasterize(shapes, out_shape=(HEIGHT, WIDTH),
                        transform=TRANSFORM, dtype="uint8")
    depth = grid(source / "depth-to-bedrock.tif", -9999, "float32")
    valid = np.isfinite(depth) & (depth >= 0) & (geology > 0)
    wet = grid(source / "wetlands-1280m.tif")
    wet = np.where((wet >= 1) & (wet <= 5) & (geology > 0), wet, 0)

    # Preserve permanent crops as well as temporary arable crops. The NALCMS
    # class is cropland, whereas GALF deliberately excludes permanent crops.
    cover = grid(source / "landcover-north-america.tif")
    canada = grid(source / "canada-landcover-960m.tif")
    cover = np.where((canada > 0) & (canada <= 19), canada, cover)
    fraction = grid(source / "GALF_2020.tif", -1, "float32",
                    Resampling.average) * 100
    fraction = np.where((fraction >= 0) & (fraction <= 100), fraction, -1)
    # GALF fractions are 0..1; class 15 supplies an independent
    # observation, including perennial cropland absent from the arable map.
    fraction = np.where(cover == 15, np.maximum(fraction, 50), fraction)
    fraction = np.where((cover > 0) & (cover <= 19) & (fraction < 0),
                        0, fraction)
    # GSC R denotes >75% exposed rock; veneer units are thin/discontinuous.
    # Keep the finer depth model in observed crop and wetland pockets rather
    # than extending generalized outcrops through agricultural islands.
    dry_uncultivated = (fraction < 0.1) & (wet == 0)
    depth = np.where((geology == 1) & dry_uncultivated,
                     np.minimum(depth, 1), depth)
    depth = np.where((geology == 2) & dry_uncultivated,
                     np.minimum(depth, 2), depth)
    # Round UP: a coarse depth cell must not prematurely erase deep deposits.
    bins = np.where(valid, np.searchsorted(DEPTHS, depth, side="left") + 1, 0)
    yield "north_america.bedrock", encode(bins, ".ABCDEFGHI")
    yield "north_america.surficial", encode(geology, ".RVTLOSX")
    yield "north_america.wetlands", encode(wet, ".BFSMW")
    bands = np.where(fraction < 0, 0,
                     1 + np.searchsorted([0.1, 5, 20, 40, 60, 80], fraction))
    yield "north_america.cropland", encode(bands, ".ABCDEFG")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    for filename, content in build(args.source):
        path = ROOT / "data/raw" / filename
        if args.check:
            if path.read_text(encoding="utf-8") != content:
                raise SystemExit(f"{filename} differs from the generated data")
        else:
            path.write_text(content, encoding="utf-8", newline="\n")
        print(filename)


if __name__ == "__main__":
    main()
