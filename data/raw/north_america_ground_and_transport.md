# North America ground and transport

In North America worlds, press **Shift+Y** on the overmap to open the continent chart.
Move with the overmap direction controls, zoom with the overmap zoom bindings,
and use **Shift+Y** or the quit binding to return. Read a state, province,
territory, or federal district road map to unlock its road, river, lake, and
city details for the character. Debug mode displays all details. The usual
road-map loot rolls still apply. Local charts get the highest weight.

## Ground and temperature

The grass, forest-floor, and moss variants preserve the USDA soil class
underneath them. Their original movement, cover, grazing, and plowing rules
come from the corresponding terrain definitions.

The frozen-ground layer is sampled at 0.5° from the North American subset of
the GGD318 Permaice shapefile. Its continuous, discontinuous, sporadic, and
isolated classes set deterministic patch coverage through generated underground
levels. Frozen sediment and frozen bedrock replace natural solid earth and rock
and preserve open underground rooms and tunnels. See the
[substrate notes](north_america_substrate.md) for depth assumptions, Canadian
bedrock, wetlands and agriculture.

Brown, J., Ferrians, O., Heginbottom, J. A., and Melnikov, E. (2002).
*Circum-Arctic Map of Permafrost and Ground-Ice Conditions, Version 2*.
NASA National Snow and Ice Data Center DAAC. Permaice shapefile, North American
grid. Accessed 2026-11-15. [Dataset and citation](https://doi.org/10.7265/skbg-kf16)

Ground temperature tends to the local annual climate normal. Seasonal and
daily variations decay at different rates with depth. Each underground level is four metres below local grade. See the
[atlas elevation notes](north_america_elevation.md) for the datum and climate model.
[Very shallow soil temperature model](https://doi.org/10.1186/s40517-019-0135-6)

## Roads and settlements

The transport file uses the same projection and one-metre world scale as
`north_america.atlas`. Natural Earth supplies the continental road network.
Its alignments are generalized. Local streets and connections from procedural
towns to mapped roads still use the game generator. Intersections and road
crossings are simplified at the overmap grid resolution. The chart uses the
same roads and the existing Natural Earth river, lake, and city layers.
[Natural Earth cultural vectors](https://www.naturalearthdata.com/downloads/10m-cultural-vectors/)
[Natural Earth physical vectors](https://www.naturalearthdata.com/downloads/10m-physical-vectors/)

Mapped routes are laid across water even when an overmap contains no dry land.
The [NYC Street Centerline](https://data.cityofnewyork.us/d/inkn-q76z) fills gaps
in the East River crossings, the Harlem River Washington Bridge, the FDR Drive,
West Street, and sections of the Henry Hudson Parkway. The supplemental
`north_america_nyc.transport` uses the same projected segment format as the
main transport file. It also includes generalized George Washington and
Queensboro bridge decks and their approaches. Parallel carriageways on the
major East River bridges share a centreline. Mapped crossings use raised
decks, original bridges and bridgeheads, with curved deck sections joining
turns in the mapped routes. [NYC DOT bridge inventory](https://www.nyc.gov/html/dot/html/infrastructure/bridges.shtml)

Road width uses the expressway class and the population of nearby cities in
areas without lane counts. The Ontario Road Network segment layer supplies
the Highway 401 core and collector road geometry and lane counts from Milton
through Mississauga. The game uses a single centerline there and compresses the
12-lane cross section to fit a 24-square overmap tile. Broad highway spawns
face along the road and are placed to the right of their direction of travel.
[Ontario Highway 401 widening](https://news.ontario.ca/en/release/1002578/ontario_expands_highway_401_in_mississauga_and_milton)
[Ontario Road Network Composite](https://data.ontario.ca/en/dataset/ontario-road-network-orn-composite)
Contains information licensed under the [Open Government Licence – Ontario](https://www.ontario.ca/page/open-government-licence-ontario).

Military bases use country and jurisdiction density weights informed by
public national and provincial summaries. Their individual sites are generated
by the game. The counts in these catalogs cover different categories and the
density weights are a gameplay approximation for large bases. [U.S. DoD
FY2024 financial report](https://comptroller.defense.gov/Portals/45/Documents/afr/fy2024/DoD_FY24_Agency_Financial_Report.pdf)
[Canadian Armed Forces footprint](https://www.canada.ca/en/department-national-defence/corporate/reports-publications/proactive-disclosure/welcome-package-minister-national-defence/canadian-armed-forces/introduction-canadian-armed-forces/department-national-defence-canadian-armed-forces-footprint.html)
[Mexico military zones summary](https://transparencia.sedena.gob.mx/pdf/Informe_Rendicion_cuentas_2018-2024/MEMORIA%20DOCUMENTAL/SDN_MD-13.pdf)

Classic random worlds keep their procedural highway grid, original military
base rule, and generic road-map stock. Previously generated sections retain
their terrain. Physical roads and frozen ground appear on newly generated map
tiles.

## Railroads

North America atlas worlds load mapped continental rail corridors from
`north_america_rail.transport` when `place_railroads` is enabled. Procedural
railroads and rail-connected station specials remain disabled in atlas mode.
Mapped lines use the same spherical azimuthal equidistant projection and 24 m
overmap tile grid as `north_america.transport`, with canonical 4-connected
links across overmap boundaries. Tracks place `railroad_bridge` spans over
water (allowing z=1 overpasses and bridgeheads) and `railroad_level_crossing`
where straight tracks cross ordinary straight two-lane roads perpendicularly,
while leaving controlled-access freeways, wide avenues, existing road bridges,
and placed special sites intact. The **Shift+Y** continent chart renders mapped
rail lines with `#` alongside highways, roads, rivers, and cities inside
revealed jurisdictions.

Source data: Natural Earth 1:10m North America Railroads (`ne_10m_railroads_north_america.zip`,
version 4.1.0, Public Domain), filtered to `USA`, `CAN`, and `MEX` with
`featurecla = "Railroad"`, simplified at 45 m, and subdivided into segments at
most 3 km long (72,622 segments / ~149,769 km).
[Natural Earth 1:10m cultural vectors](https://www.naturalearthdata.com/downloads/10m-cultural-vectors/)
([archive](https://naturalearth.s3.amazonaws.com/10m_cultural/ne_10m_railroads_north_america.zip)).

## Regenerating data

Use the same GIS dependencies as the original atlas. Download the Natural Earth
`ne_10m_roads.zip` and `ne_10m_admin_1_states_provinces.zip` archives, and the
GGD318 `permaice.shp`, `.shx`, `.dbf`, and `.prj` files. The Ontario input is
a GeoJSON export of the Ontario Road Network Composite Segment FeatureServer
layer 5 with envelope `-79.87,43.50,-79.55,43.68` in EPSG:4326, filter
`ROUTE_NUMBER LIKE '%401%' AND ROAD_CLASS = 'Freeway'`, and fields
`FULL_STREET_NAME,ROAD_CLASS,ROUTE_NUMBER,NUMBER_OF_LANES`. Use EPSG:4326 for
the export.

```sh
python tools/generate_north_america_ground.py --permafrost /path/permaice.shp
python tools/generate_north_america_transport.py /path/ne_10m_roads.zip /path/ne_10m_admin_1_states_provinces.zip /path/ontario-401.geojson
python tools/generate_north_america_railroads.py /path/ne_10m_railroads_north_america.zip
```

All commands accept `--check`.


## Rural ramp outlets and elevated crossings

Ramp outlets search the dry ordinary-road network on their own side of the
freeway, including city streets where enabled. The bounded search avoids
wide highway cells and water and draws a continuous connector to the chosen
road. Rural motorway interchanges also provide local access ramps where an
ordinary-road connection can be found; the motorway-to-motorway links remain.

Ordinary road links beneath an elevated freeway retain their ground-level
terrain and connectivity. Narrow mapped roads keep a separate direction mask
so diagonal freeway rasterization cannot erase shared ordinary-road arms.
Generated city streets also retain their own direction mask. Both bridge support
tiles and preserved ordinary-road tiles identify the raised deck above them when
ground routes are collected.
The raised deck stays on the level above. Ground
map generation includes the placed ordinary-road arms, including arms that
were added by specials rather than the atlas raster. These generation changes
affect newly generated terrain; existing saved map tiles are not rewritten.

At a local-road interchange, both ramp pairs connect through the crossing road.
Searching for an additional same-side street can extend that road, but failure
to find one does not remove half of an otherwise connected interchange.

In atlas worlds, the Church Community's display name uses the state, province
or territory of an available faction member. With no locatable member it uses
`Regional Church Community`. The faction ID stays `gods_community`; ordinary
worlds retain the original faction name. Dialogue uses the generic Church
Community name rather than referring to New England everywhere. Region names
come from atlas jurisdictions and cities, without generating remote maps.
