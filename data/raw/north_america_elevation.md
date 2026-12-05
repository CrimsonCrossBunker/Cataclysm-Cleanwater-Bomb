# North America elevations

Atlas worlds use metres above sea level for weather, oxygen, land grade and
the overmap coordinates and survey display. The physical range is -16,384
to 16,384 metres. The atlas projection treats one map square as one
horizontal metre. Each structural level represents four metres from local
grade. The overmap cursor and debug travel use that datum for height, and
debug travel rounds to the nearest available level. The local map loads a
bounded window of levels around destinations outside the original range.
New strata use the ordinary rock and open-air terrain. Existing buildings,
basements and utility tunnels use their original layouts. Classic worlds
and mod dimensions use the original structural range.

House floors use a level site at the centre of their overmap tile. City
generation rejects larger building footprints with more than one floor of
height difference between the surface lots. Lakes have a flat waterline
estimated from shoreline elevations. Mapped river reaches follow a downhill
profile fitted to their centreline, with the bank and water positions still
set by the existing atlas. This is a profile for each mapped reach, without
a hydraulic network simulation of flow or confluence heights.

The legacy surface interpolation uses shared shoreline vertices for neighboring
land and water cells. Land away from water retains bilinear DEM interpolation. River
samples are capped below the DEM on both sides of the mapped channel;
the 0.25 m freeboard is a model allowance, not a measured flood level.
Lakes use the lowest available shoreline sample as their outlet constraint
rather than a shoreline median that could put water above a low bank.

Newly generated water stores the waterline directly as a centimetre grade,
separately from the terrain interpolation and the bed. A lake therefore has
one physical surface height, a river is level across each centreline cross
section and descends along its fitted profile, and the sea surface is zero
metres. Water remains on its existing structural `z=0`: the local waterline
is the datum for its underwater layers, not a replacement for every land
tile's local surface datum. No surface overmap, building or bridge is moved
to a different structural level. Existing chunks are not rewritten, and
their ungraded terrain retains the legacy surface-height lookup.

Natural shoreline squares are processed inside special sites as well as
wilderness; structures, roads, furniture, vehicles and existing grades are
protected. A five-square binomial filter rounds small polygon corners.
An exact Euclidean distance field follows that shoreline into the land, so
the natural bank forms a continuous shore-parallel band. Its width varies
from 24 to 96 metres using the height difference to an inland sample and a
15% reference grade allowance, with smoothstep weights joining the waterline
to the original terrain. This is a soft design target, not a slope limit:
strong DEM relief can remain steep, and terrain beyond the band is retained.
The distance field includes a 98-metre halo; adjacent chunks agree on both
nearest-water positions and grades within the band. Two separable passes
compute the distances without a radius search for each land square. A
bounded 32-entry cache reuses immutable geometry across generation stages.

Trees, shrubs and saplings take the same bank grade as the surrounding soil.
Saplings have the `YOUNG` flag without `TREE`, and must also be eligible for
replacement where the source mask says water. The final postprocessing pass
cleans newly generated water again after queued changes and Lua callbacks;
saved submaps remain excluded. Source coastlines, lake outlines and river
alignments are retained; the filter cannot restore missing vector detail.

Natural furniture does not shield an underlying land square from shoreline
classification. Wild flowers, organic vegetation and natural boulder/rock
mounds are removed from newly generated water; constructed furniture remains
protected. Fresh shallow-water vegetation is selected from the region's
existing water-plant mapping using absolute coordinates and smooth patches,
so its distribution follows the final shallow band rather than original
overmap rectangles. Deep water and salt water do not receive freshwater
shore plants. Repeated generation stages select the same plants without
consuming additional world-generation random numbers.

The tile renderer stops collecting submerged layers beneath a deep-water
surface when the observer is above water. Diving restores submerged layer
collection and invalidates the view cache. This changes render collection,
not the simulation's floor, transparency or movement rules. Snow queries are
also skipped on water. No frame-time improvement has been measured.

## Hydrology supplement and underwater strata

`north_america.hydrology` supplements the unchanged terrain atlas with USGS
data retrieved December 4, 2026. It contains 2,402 WBD HUC8 drainage units
for the contiguous US and Alaska, simplified to 0.01 degrees, and 26
unambiguous matches between existing atlas lakes and nonzero NHDPlusV2
NHDWaterbody reference elevations. Twenty matches also provide usable
mean/maximum depth attributes. Geometry overlap must exceed 35% of the
larger feature; ambiguous matches and unknown HUCs are rejected. Lake index
and an anchor vertex are checked again when loading the supplement.

The [USGS WBD](https://www.usgs.gov/national-hydrography/about-national-hydrography-products)
defines drainage areas, not water outlines or water levels. Its HUC8 codes
validate and identify the source reference records; a basin is never filled
with water or flattened. The bundled boundaries are attribution/index data.
[NHD waterbody elevations](https://www.usgs.gov/ngp-standards-and-specifications/national-hydrography-dataset-nhd-data-dictionary-feature-classes)
are static reference stages in metres using legacy source-map vertical
datums, not synchronized contemporary gauge readings. Zero is ambiguous
with missing source values and is excluded; valid negative elevations are
retained. The supplement does not claim a harmonized modern vertical datum.
Outside these matches, the existing DEM-derived waterline remains the
fallback. No gauge-stage values are treated as absolute altitudes. River
cross sections still use the existing DEM-derived reach profiles, without
a surveyed flow or confluence model.
Mapped reaches whose endpoints touch a lake blend into that lake's shared
waterline over the final 128 metres near its shore; mapped sea outlets blend
into zero metres. This prevents a separate river fit from leaving a water
step at the receiving body. It does not infer dams or solve the full river
network. Uniform-terrain generation and subsequent map extras receive the
same shoreline pass, rather than bypassing it through their fast paths.

Ocean beds use the negative terrain-grid samples where available. For the
twenty lakes with depth attributes, a smooth basin estimate grows with
distance from the shoreline and is bounded by the recorded maximum depth;
it is not a lake bathymetric survey. River beds use a smooth cross-channel
estimate between 0.5 and 4 metres deep where surveyed depths are unavailable.
Unmatched lakes retain the regional depth fallback. All bed elevations are
limited to the supported physical altitude range.

Four-metre structural layers remain storage/navigation containers. The bed
layer is `floor((bed altitude - local waterline) / 4)`, at most -1, and its
centimetre grade removes that structural offset to retain the actual bed
altitude. This avoids rounding the physical bed to a four-metre staircase;
it does not replace the engine's discrete vertical movement rules. Water
above the bed uses water cubes, with rock below. Only the original bounded
overmap layers are materialized; deeper terrain is resolved on demand and
only nearby map chunks are generated. Thousands of deep-water layers are
not allocated during world creation or loading. Existing underwater chunks
and their saved structures remain authoritative.
Squares whose calculated height already matches the legacy surface datum
do not acquire redundant stored grades, preserving compact uniform ocean
chunks rather than expanding every deep-water layer into per-square data.

To reproduce the supplement with Python 3.10+ and Shapely 2.1.2:

```sh
python tools/generate_north_america_hydrology.py /path/to/source-cache data/raw/north_america.atlas data/raw/north_america.hydrology --source-date 2026-12-04 --download
```

The raw GeoJSON pages stay in the source cache. The output records their
SHA-256 digests and the canonical source atlas digest. Use `--check` without
`--download` to compare a regeneration without changing files. Downloads
are a fixed source snapshot; changed service pagination is rejected rather
than silently publishing a partial reference table. No network request is
made by the game.

Mapped wide road crossings reserve their full carriageway on the water
and both banks. Decks and bridgeheads use the mapped road alignment and
width. The water remains on its navigable structural level beneath the
deck. Each complete water crossing has one flat deck height, at least as high
as its abutments and the waterline plus five metres. This allows four metres
for small craft and one metre for bridge structure, as a gameplay design
allowance. Low banks require approach grades. High banks can join a nearly
level deck even though the deck and river use separate structural layers.
Clearance uses the actual atlas waterline, not an interpolated valley-bank
sample plus clearance. Low banks therefore retain a raised bridge and ramps;
a deep valley can meet a flat deck at bank height without an extra lift above
the banks. The deck remains on its separate upper structural layer in both
cases, preserving the lower water surface.

Water bridges are planned separately for each mapped road or procedural city
arterial. City street identities are followed through the grid's raster steps;
the crossing uses a straight chord between its banks, retaining its carriageway
width rather than merging neighboring roads into one broad bridge. The deck and
both structural ramp bands follow that chord. Ramp bands move inland to clear
transverse streets, which can continue underneath the deck. No side-entry ramps
are added. Guardrails follow the outer carriageway edges.
Bridge planning uses a bounded, cached neighborhood of the source road and
water geometry; incomplete crossings at the query boundary keep the existing
fallback. Complete crossings can span neighboring overmaps independently of
their generation order.

Both sides of a structural ramp store the same physical elevation, with the
four-metre structural offset removed once on the upper level. Ramp bands
account for diagonal steps. Longitudinal approach length grows with the required rise,
using an 8% design target, and joining road strokes blend their surface
grades instead of abruptly switching between projected centerlines. The
regional DEM remains approximate and does not encode engineering surveys.

City crossings follow each approach's actual centerline and tangent. Zebra
bars align with approaching traffic, stay within the pavement, and sit
outside the intersecting carriageways. The requested yellow waiting line
occupies only the incoming side, behind the crossing. Geometric placement
references [FHWA crosswalk guidance](https://mutcd.fhwa.dot.gov/pdfs/11th_Editionr1/part3r1.pdf);
the in-game tile scale and requested yellow line are retained.

Intersection marking removal includes the approaches through the waiting
stripe, so centerlines cannot curl across a crossing or continue into the
junction. Crossings sample both actual curbs and use an averaged approach
tangent through short bends. Their four-metre bands and two-metre bars
avoid isolated single-tile diagonal specks. White lane paint reuses the
native `t_zebra` visual through `looks_like`, including on elevated decks.

Controlled-access wide roads have a central barrier and separated opposing
carriageways. Through crossings use one raised route with five metres of
physical clearance and approach grades, leaving the other road below.
Overpass approaches grow toward a 6% grade using the elevations at both
ends. Their structural transitions run across the road at the two ends;
the sides of a freeway overpass do not create additional up/down ramps.
Bridge rendering assigns each road square to its applicable spans and
structural level instead of choosing one nearby span for an entire tile.
Overlapping profiles use their upper envelope, and land approaches and
bridge decks use the same height function. Structural transition squares
use the carried road's deck height on both levels, without averaging it
with a road below. Nearby narrow streets remain present beneath the deck.

Freeway and access-ramp edges use paved shoulders and outer guardrails,
without sidewalks. At merges, connecting pavement takes precedence over
shoulders and the guardrail follows the combined same-level corridor,
leaving the ramp entrance open. Local-road connectors extend beyond both
ramp junctions, and the two ends use their respective approach lengths.
Local crossings, including side roads ending at the highway, have narrow
connecting roads and curved one-way ramp
footprints. Access is grouped into 1.536 km urban and 3.072 km rural spatial
cells, selecting a nearby crossing within each road corridor; these are
game-generation densities, not literal minimum interchange distances.
Terrain and source-road geometry can prevent a connection.
These are procedural layouts, not reconstructions of surveyed interchanges.
The access arrangement references
[FHWA's Interstate access guide](https://www.fhwa.dot.gov/design/interstate/pubs/access/access.pdf).

Rural service connections use a deterministic 76.8 km station lattice with
jitter, giving approximately 38--115 km along a straight dominant axis,
and longer distances on diagonals or when a site cannot be placed. Paired
native gas stations sit outside the main carriageway, reached by ramps,
a crossing road and short access spurs. They do not open a gap in the median.
This follows the off-highway service arrangement described in the
[FHWA Interstate FAQ](https://www.fhwa.dot.gov/interstate/faq.htm).

Existing paved parking and drive-through approaches can extend across up to
six metres of clear frontage to an adjoining wide city road. Connections
are three to six metres wide, preserve building walls and furniture, and
blend the driveway height into the street approach.

Generation changes apply to new areas. Existing saved bridge layouts and
stored surface grades are not rewritten.

Natural embankment skirts include trees and shrubs as well as diggable soil.
Vegetation therefore shares the neighboring ground profile instead of staying
on an isolated high column when the surrounding soil is graded. Natural trees
and shrubs are excluded from foundation detection and from neighboring pad
sources. Generation reads adjoining stored grades but does not backfill or
reshape an already generated neighbor. The transition to an older area can
therefore retain that area's original seam.

Natural shore tiles sample the existing atlas polygons and river corridors at
one-metre spacing, with a shared three-metre halo for shallow-water transitions.
This removes the 24-metre staircase from local river, lake and sea banks without
replacing the continental elevation grid, water levels or overmap geography.
Buildings, roads, bridges, vehicle squares and existing grades are preserved.
Only newly generated natural terrain is reshaped.

Procedural local-road connections sample the intervening height profile, add
a slope cost and reject new land edges steeper than 12%. Nearby mapped narrow
rural routes use a bounded terrain-cost search within 24 overmap tiles of their
source corridor, retaining their endpoints and mapped water crossings. The
preferred grade is 8%, a soft gameplay target rather than a guarantee or a
surveyed engineering design.
The planner retains the original section if it cannot find a dry detour.
Source wide-road alignments remain unchanged to preserve the shared
viaduct/interchange registry. Distant continent-chart queries retain the
generalized source lines. Queries are clipped to the relevant source interval
before planning. Results are cached per source section, rather than planning
an entire source segment on a local cache miss. Each section is at most 32
overmap tiles long and expands at most 512 search nodes before retaining the
original section. The source transport atlas is shared across query visitors;
it is not parsed into separate copies for each visitor type. Flat sections
skip the water raster and route search. Failed narrow-bridge searches are
cached as well as successful ones.
Wide-road-only visitors filter out narrow source roads before planning, and
their arterial grid queries exclude those unused mapped narrow roads. Chart
queries never run terrain detour searches.
The generated city grid also omits land links steeper than 12%, so terrain can
leave hillside streets ending at a cliff rather than running straight over it.
Mapped narrow roads participate in the same straight crossing plan. Their
upper decks preserve the underlying water level, and grades on both structural
ramp levels describe the same physical profile. Incomplete crossing searches,
or crossings without clear ramp sites within the bounded search, keep the
existing fallback rather than flattening only part of a bridge.

Land-only special footprints are checked against the same smoothed shoreline
used for natural map generation. Every surface overmap tile must remain dry,
including a four-metre setback. Specials that explicitly accept river, lake,
ocean, or shore locations retain their waterfront placement rules, including
docks and marinas. These checks only affect new placement.

Far-outskirts starts in atlas worlds first sample the existing urban footprint
and land mask. They can look up to 32 overmaps away from the selected origin,
but generate at most twelve candidate overmaps with rural land. This permits
leaving a large metropolitan footprint without generating every intervening
city map. Ordinary and campus starts retain their existing search behavior.
The design follows the terrain, vertical-alignment and switchback principles
in [FHWA PDDM Chapter 9, sections 9.3.1.3 and 9.3.6](https://highways.fhwa.dot.gov/sites/fhwa.dot.gov/files/Chapter_09.pdf).

Road generation indexes nearby route strokes for intersection and continuity
queries instead of scanning every street in the planning neighborhood for
each candidate. Streets far from controlled-access corridors are excluded
from that planner. Long source rasters skip directly to the requested tile
interval while preserving the native t=0 Bresenham phase and edge links.
Bridge and interchange plans use bounded LRU caches with shared ownership,
so eviction retains other warm entries and cannot invalidate active queries.
Road grades select nearby plans once per generated map tile. Crosswalk
layouts are cached by the exact approach paths and widths, allowing adjacent
tiles to reuse curb fitting while changed geometry gets a different key.

The portable data asset uses a light continental elevation grid, with
interpolation between samples. It models the broad slope and altitude of
terrain and cannot reconstruct individual cuts, embankments or cliffs.
Walking costs increase on climbs and steep descents. ASCII arrows on open
ground point uphill in eight directions. The 2D renderer shades slope
with a light direction and a surface normal, using the existing tile grid.
Repeated relief drawing reuses a bounded cache of immutable per-square slopes.
Terrain and stored-grade eligibility are still checked live, so a newly built
floor does not inherit an obsolete relief overlay. No frame-time improvement
has been measured for this change; save inspection and source analysis do not
replace gameplay profiling.

## Terrain source and format

[Mapzen Terrain Tiles](https://registry.opendata.aws/terrain-tiles/) from the
public AWS Terrarium layer, zoom 6, accessed November 17, 2026. Elevation
samples are nearest-pixel readings converted to whole metres and stored in
a gzip stream. After the eight-byte magic `CCBDEM1\n`, there are 2,341
south-to-north rows, each with 5,671 signed, little-endian 16-bit values
from west to east. Sample centres start at latitude 6 + 1/120 degrees and
longitude -195 + 1/120 degrees, advancing by 1/30 degree in both axes.
Wrap longitude to [-180, 180) before looking up Terrarium pixels. Use the
standard Web Mercator pixel transform at 16,384 pixels worldwide, take the
floor of each pixel coordinate, and decode `R * 256 + G + B / 256 - 32768`.

Source credits follow the [Mapzen attribution guide](https://github.com/tilezen/joerd/blob/master/docs/attribution.md):

- ArcticDEM terrain data DEM(s) were created from DigitalGlobe, Inc., imagery
  and funded under National Science Foundation awards 1043681, 1559691, and 1542736.
- Canada terrain data contains information licensed under the Open Government Licence - Canada.
- Mexico terrain data source: INEGI, Continental relief, 2016.
- Global ETOPO1 terrain data: U.S. National Oceanic and Atmospheric Administration.
- United States 3DEP (formerly NED) and global GMTED2010 and SRTM terrain data
  courtesy of the U.S. Geological Survey.
- European terrain data uses Copernicus data and information funded by the
  European Union - EU-DEM layers. Norway terrain data: Kartverket.

## Weather and movement

A regional climate station's optional `elevation_m` is the elevation of its
temperature record. When absent, the atlas samples the DEM at the station
location. Neighbouring stations' reference heights use the same weights as
their monthly temperatures. The standard lapse correction applies the height
difference from that reference to the destination. Underground temperature
tends toward the annual mean at the surface directly above with reduced
seasonal and daily swings.

Oxygen availability uses the ratio of local to sea-level pressure, with the
oxygen fraction held constant. Wind combines a bounded terrain exposure
estimate and a height-above-ground power law. The existing weather-system
pressure variable continues to represent synoptic weather. The grade cost is
a bounded gameplay approximation of the measured increase in the work of
walking uphill and braking on steep descents.

- [NASA standard atmosphere model](https://www1.grc.nasa.gov/beginners-guide-to-aeronautics/earth-atmosphere-equation-metric/)
- [NREL Wind Resource Assessment Handbook](https://nrel.gov/docs/legosti/fy97/22223.pdf)
- [Minetti et al., Energy cost of walking and running at extreme uphill and downhill slopes](https://doi.org/10.1152/japplphysiol.01177.2001)
- [USGS DEM surface treatments](https://www.usgs.gov/ngp-standards-and-specifications/lidar-base-specification-digital-elevation-model-surface)
