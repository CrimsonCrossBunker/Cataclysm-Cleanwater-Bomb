#!/usr/bin/env python3
"""Compile the Natural Earth North America railroad network."""

import argparse
import json
import math
import shutil
import tempfile
import zipfile
from pathlib import Path

import shapefile
from pyproj import CRS, Transformer
from shapely import transform
from shapely.geometry import shape

from generate_north_america import LATITUDE, LONGITUDE, RADIUS, components

ROOT = Path(__file__).resolve().parents[1]
DATA = ROOT / "data"
COUNTRIES = {"USA", "CAN", "MEX"}
RAIL_FEATURE = "Railroad"


def compact_json(records):
    return "[\n" + ",\n".join(
        "  " + json.dumps(entry, ensure_ascii=False, separators=(", ", ": "))
        for entry in records
    ) + "\n]\n"


def open_shapefile(source):
    if source.suffix.lower() != ".zip":
        return shapefile.Reader(str(source), encoding="utf-8"), None
    temp_dir = Path(tempfile.mkdtemp(prefix="na_rail_"))
    with zipfile.ZipFile(source) as archive:
        archive.extractall(temp_dir)
    matches = sorted(temp_dir.rglob("*.shp"))
    if not matches:
        shutil.rmtree(temp_dir, ignore_errors=True)
        raise SystemExit(f"No .shp file found inside {source}")
    return shapefile.Reader(str(matches[0]), encoding="utf-8"), temp_dir


def project_railroads(source):
    projection = Transformer.from_crs(
        "EPSG:4326",
        CRS.from_proj4(
            f"+proj=aeqd +lat_0={LATITUDE} +lon_0={LONGITUDE} "
            f"+R={RADIUS} +units=m"
        ),
        always_xy=True,
    )
    network = set()
    reader, temp_dir = open_shapefile(source)
    try:
        for record in reader.iterShapeRecords():
            attributes = record.record.as_dict()
            if (
                attributes.get("sov_a3") not in COUNTRIES or
                attributes.get("featurecla") != RAIL_FEATURE
            ):
                continue
            for part in components(
                shape(record.shape.__geo_interface__), "LineString"
            ):
                if (
                    len(part.coords) < 2 or
                    part.bounds[2] - part.bounds[0] > 180
                ):
                    continue
                line = transform(
                    part, projection.transform, interleaved=False
                ).simplify(45)
                if line.is_empty:
                    continue
                for (x0, y0), (x1, y1) in zip(
                    line.coords, list(line.coords)[1:]
                ):
                    count = max(
                        1, math.ceil(math.hypot(x1 - x0, y1 - y0) / 3000)
                    )
                    for index in range(count):
                        xa = x0 + (x1 - x0) * index / count
                        ya = y0 + (y1 - y0) * index / count
                        xb = x0 + (x1 - x0) * (index + 1) / count
                        yb = y0 + (y1 - y0) * (index + 1) / count
                        a = (math.floor(xa / 24), math.floor(-ya / 24))
                        b = (math.floor(xb / 24), math.floor(-yb / 24))
                        if a != b:
                            network.add(tuple(sorted((a, b))))
    finally:
        reader.close()
        if temp_dir is not None:
            shutil.rmtree(temp_dir, ignore_errors=True)
    return [(1, *a, *b) for a, b in sorted(network)]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "railroads",
        type=Path,
        help="Natural Earth ne_10m_railroads_north_america.zip or .shp path",
    )
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    records = project_railroads(args.railroads)
    output = DATA / "raw/north_america_rail.transport"
    contents = compact_json(records)
    if args.check:
        if output.read_text(encoding="utf-8") != contents:
            raise SystemExit(f"{output.name} is out of date")
    else:
        output.write_text(contents, encoding="utf-8", newline="\n")
    print(f"Wrote {len(records)} railroad segments to {output.name}")


if __name__ == "__main__":
    main()
