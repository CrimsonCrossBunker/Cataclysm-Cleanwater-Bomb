#!/usr/bin/env python3
"""Match USGS reference water elevations and WBD units to the existing atlas.

Requires Shapely 2.1.2. Raw downloads stay in the supplied cache directory.
"""

import argparse
import hashlib
import json
import math
from pathlib import Path
import urllib.parse
import urllib.request

from shapely import make_valid
from shapely.geometry import Polygon, shape
from shapely.strtree import STRtree

LATITUDE = 42.47
LONGITUDE = -71.2894
RADIUS = 6371000


def download(directory):
    directory.mkdir(parents=True, exist_ok=True)
    files = []
    for offset in (0, 1000, 2000):
        name = (
            "lake-levels.json" if offset == 0 else f"lake-levels-{offset}.json"
        )
        params = {
            "f": "json",
            "limit": 1000,
            "offset": offset,
            "filter": ("elevation > 0 AND elevation < 9000 AND areasqkm >= 1"),
            "filter-lang": "cql2-text",
        }
        base = (
            "https://api.water.usgs.gov/fabric/pygeoapi/collections/"
            "nhdwaterbody/items"
        )
        files.append((name, base, params))
    files.append(
        (
            "lake-levels-negative.json",
            base,
            {
                "f": "json",
                "limit": 1000,
                "filter": (
                    "elevation < 0 AND elevation > -400 AND areasqkm >= 1"
                ),
                "filter-lang": "cql2-text",
            },
        )
    )
    for offset, name in ((0, "wbd8.json"), (2000, "wbd8-tail.json")):
        params = {
            "f": "geojson",
            "where": "huc8 < '20'",
            "outFields": "huc8,name",
            "outSR": 4326,
            "maxAllowableOffset": 0.01,
            "geometryPrecision": 5,
            "resultOffset": offset,
            "resultRecordCount": 2000,
        }
        base = (
            "https://hydro.nationalmap.gov/arcgis/rest/services/"
            "wbd/MapServer/4/query"
        )
        files.append((name, base, params))
    for name, base, params in files:
        path = directory / name
        if not path.exists():
            url = base + "?" + urllib.parse.urlencode(params)
            with urllib.request.urlopen(url, timeout=90) as response:
                path.write_bytes(response.read())


def geographic(vertex):
    east, south = vertex
    north = -south
    distance = math.hypot(east, north)
    if distance == 0:
        return LONGITUDE, LATITUDE
    lat0 = math.radians(LATITUDE)
    arc = distance / RADIUS
    lat = math.asin(
        max(
            -1,
            min(
                1,
                math.cos(arc) * math.sin(lat0) +
                north / distance * math.sin(arc) * math.cos(lat0),
            ),
        )
    )
    lon = math.atan2(
        east * math.sin(arc),
        distance * math.cos(lat0) * math.cos(arc) -
        north * math.sin(lat0) * math.sin(arc),
    )
    return LONGITUDE + math.degrees(lon), math.degrees(lat)


def render(atlas_path, directory, source_date):
    names = (
        "lake-levels.json",
        "lake-levels-1000.json",
        "lake-levels-2000.json",
        "lake-levels-negative.json",
        "wbd8.json",
        "wbd8-tail.json",
    )
    sources = {
        name: json.loads((directory / name).read_text(encoding="utf-8"))
        for name in names
    }
    bodies = {}
    for name in names[:4]:
        for feature in sources[name]["features"]:
            props = feature["properties"]
            if -400 < props["elevation"] < 9000 and props["elevation"] != 0:
                bodies[props["comid"]] = feature
    expected = (
        sources[names[0]]["numberMatched"] + sources[names[3]]["numberMatched"]
    )
    if len(bodies) != expected:
        raise ValueError(
            f"Incomplete NHD pagination: {len(bodies)} / {expected}"
        )
    bodies = [bodies[key] for key in sorted(bodies)]
    polygons = [make_valid(shape(f["geometry"])) for f in bodies]
    tree = STRtree(polygons)
    basins = {}
    for name in names[4:]:
        for feature in sources[name]["features"]:
            props = feature["properties"]
            basins[props["huc8"]] = feature
    atlas = json.loads(atlas_path.read_text(encoding="utf-8"))
    lakes = []
    for index, rings in enumerate(atlas["lakes"]):
        outer = [geographic(p) for p in rings[0]]
        holes = [[geographic(p) for p in r] for r in rings[1:]]
        polygon = make_valid(Polygon(outer, holes))
        matches = []
        for candidate in tree.query(polygon):
            reference = polygons[candidate]
            overlap = polygon.intersection(reference).area
            score = overlap / max(polygon.area, reference.area)
            if score >= 0.35:
                matches.append((score, int(candidate)))
        matches.sort(reverse=True)
        if not matches:
            continue
        if len(matches) > 1 and matches[0][0] - matches[1][0] < 0.1:
            continue
        props = bodies[matches[0][1]]["properties"]
        huc = props["reachcode"][:8]
        if huc not in basins:
            continue
        mean = props.get("meandepth") or 0
        maximum = props.get("maxdepth") or 0
        if not 0 < mean <= maximum < 2000:
            mean = maximum = 0
        lakes.append(
            [
                index,
                rings[0][0],
                props["elevation"],
                round(mean, 2),
                round(maximum, 2),
                props["comid"],
                huc,
                props["fdate"],
            ]
        )
    result = {
        "version": 1,
        "source_date": source_date,
        "atlas_sha256": hashlib.sha256(
            json.dumps(atlas, sort_keys=True, separators=(",", ":")).encode()
        ).hexdigest(),
        "source_sha256": {
            name: hashlib.sha256((directory / name).read_bytes()).hexdigest()
            for name in names
        },
        "elevation_source": (
            "USGS NHDPlusV2 NHDWaterbody: reference elevation, metres"
        ),
        "vertical_datum": (
            "Legacy NHD source-map datum; not a live gauge reading"
        ),
        "depth_source": (
            "NHDPlusV2 modeled mean/max depth, metres; not bathymetric surveys"
        ),
        "wbd_source": (
            "USGS WBD HUC8, simplified to 0.01 degrees; drainage units only"
        ),
        "lakes": lakes,
        "watersheds": [
            [huc, basins[huc]["properties"]["name"], basins[huc]["geometry"]]
            for huc in sorted(basins)
        ],
    }
    return json.dumps(result, ensure_ascii=False, separators=(",", ":")) + "\n"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("atlas", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--source-date", required=True)
    parser.add_argument("--download", action="store_true")
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    if args.check and args.download:
        parser.error("--check is non-mutating; download sources separately")
    if args.download:
        download(args.source)
    rendered = render(args.atlas, args.source, args.source_date)
    if args.check:
        if args.output.read_text(encoding="utf-8") != rendered:
            raise SystemExit("Hydrology atlas needs regeneration")
    else:
        args.output.write_text(rendered, encoding="utf-8", newline="\n")


if __name__ == "__main__":
    main()
