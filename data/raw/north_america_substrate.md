# Canadian substrate, wetlands and North American agriculture

These layers apply only in North America worlds, in the default dimension.
Existing saved overmaps and local maps are not rewritten. Use unexplored terrain
or a new world when reviewing generation changes.

## Ground and habitats

The Canadian depth-to-bedrock layer describes **unconsolidated sediment
thickness**, not topsoil fertility or rooting depth. Depths are rounded upward
into 1, 2, 4, 8, 16, 32, 64 and 128 metre bands; the final band exceeds the
represented underground column. One underground level represents four metres.
Only natural, unexcavated `t_soil` and `t_rock` are changed. Rooms, tunnels,
foundations and water are preserved.

GSC units distinguish abundant outcrop (R), discontinuous veneer (Tv, Cv, GMv),
till, offshore clay/silt, organic deposits and sand/gravel. R means **more than
75% rock outcrop**; the map is generalized, rather than a survey of individual
outcrops. In uncultivated, non-wetland R and veneer cells, shallow ground takes
precedence over the regional depth model. Observed agricultural and wetland
pockets retain that model's sediment thickness. Thus the Clay Belt and other
thick-deposit agricultural islands are not converted to exposed Shield rock.
Mapped bogs and fens use organic topsoil. Other ground uses the North American
soil atlas where it has coverage, including prairie black soil over former lake
beds. Outside that coverage, organic deposits, offshore clay and silt, coarse
sediment, and shallow bedrock can supply a surface soil type.

CEC Level II codes 3.4 (Taiga Shield), 5.1 (Softwood Shield) and 5.2 (Mixed Wood
Shield) restrict the six new habitat palettes. Mapped bog, fen, swamp and marsh
classes select different vegetation and wetness. Thin rocky cells select jack
pine rock woodland or northern lichen woodland. Existing tree/shrub species and
`looks_like` fallbacks supply their sprites. These are simplified habitat
palettes, not measurements of individual trees or exact canopy percentages.
Habitat eligibility blends the four surrounding geographic cell centres with
the same smooth interpolation used by the ecological atlas. A weighted choice
mixes adjacent habitat classes instead of cutting at raster cell edges. Local
vegetation starts from the regional native palette and gradually mixes in the
mapped habitat cover at its margins.

The existing NSIDC extent atlas now affects solid earth as well as solid rock,
throughout generated underground levels. Continuous permafrost is always
frozen; discontinuous, sporadic and isolated coverage retains deterministic
70%, 30% and 5% patches. Frozen sediment and frozen bedrock remain distinct.
The extent dataset does **not** measure active-layer or permafrost thickness:
extending frozen columns below the surface through the game's underground
levels is a gameplay approximation. Surface soils remain seasonally exposed;
mapped open water is excluded. Small taliks are not resolved by this atlas.

## Agriculture and road corridors

GALF supplies temporary arable-crop, temporary meadow/pasture and fallow
fractions for 2020. It excludes permanent crops. NALCMS cropland observations
supplement it, including permanent crops, with Canadian 2020 coverage replacing
the older continental classification where available. The game does not have
species-specific orchard or cadastral parcel boundaries in these layers.

`FARM` special placement requires observed agriculture when atlas coverage is
available. Cold, rocky non-crop areas therefore do not receive random crop
farms or orchards; observed northern agricultural pockets remain eligible.
Additional crop fields fill only unclaimed natural terrain **after** special
and town placement. The cropland grid gives the fraction and existing regional
profiles give the parcel dimensions and alignment. Each parcel shares a
deterministic selection rank correlated with neighboring parcels, while
individual tiles still respect mapped water and ground suitability. The
selected agricultural tracts contain crops, open fallow and narrow headlands
on broad parcel edges. Strong cropland observations can support fields on
drained wetlands.

The Carrot River valley uses a more detailed crop classification in
`north_america.crop_detail`. The atlas stores run-length encoded rows in
absolute 24 m overmap cells. A detailed observation takes precedence over the
coarse coverage fraction. Consecutive cells of distinct crop classes can meet
along a narrow grass headland. Regional parcel boundaries add headlands inside
large patches of a single crop class. The Carrot River profiles distinguish
the west and east grids with bearings measured in overmap coordinates.
The coarse atlas serves areas outside the detail coverage.

The Carrot River overlay was adapted from Agriculture and Agri-Food Canada's
[Annual Crop Inventory 2025](https://open.canada.ca/data/en/dataset/89073037-d2fc-4a6d-9ce9-f0b1bcb48745).
The ImageServer export used the WGS84 bounds `-102,53.63,-101.17,53.86`,
1,750 by 850 pixels, unsigned class values, nearest-neighbor resampling,
no rendering rule and no aspect-ratio adjustment. The game projection samples
each overmap cell at its centre. The observed crop classes are barley (133),
oats (136), spring wheat (146), canola (153), peas (162), lentils (174) and
canary seed (196), encoded as `a` through `g`. A headland cell is marked on
the lower class-number side of a cardinal crop transition supported by a
parallel neighbour on each side. Pasture/forage and fallow map to `P`,
grassland to `G`, other observations to `N`, and uncovered cells to `.`.

Contains information licensed under the
[Open Government Licence – Canada](https://open.canada.ca/en/open-government-licence-canada/).

Generated cropland uses the existing farmland mapgen and `regional_crop`
selection. Farm specials keep their dedicated hayfields and retain authored row
crops on suitable mapped cropland. The withdrawn `na_cropland` IDs migrate to
existing farmland.

Mapped road arms are retained during procedural street-stub cleanup. The atlas
reserves the full mapped pavement and shoulder footprint before campuses or
other specials choose their sites. Incompatible fixed and mutable special
footprints and blob spill cannot occupy those tiles. Explicit road connection
locations remain eligible. Local surface generation clears natural vegetation
from the pavement and shoulders, including natural loose items where a mapped
narrow road replaces non-road ground. The final wilderness/crop enrichment pass
also excludes reserved corridors. Mutable placement checks required outgoing
joins against those reservations before selecting a piece, allowing a closing
piece instead of one that demands an impossible continuation. Natural specials
(`WILDERNESS` without `MAN_MADE`), including streams and meadows, treat a remaining
join on a reserved road as an intentional boundary. Other unresolved placements
retain their diagnostics.
Mapped narrow roads retain their source polylines instead of taking terrain-cost
detours. The overmap network, surface painter and bridge approaches use that same
geometry, including the complete road beyond a planned span's clipped ramp.
Cardinal raster arms of those polylines do not produce duplicate surface roads;
separate procedural street and access-road arms remain connected.
Ordinary mapped crossings retain their full linear connection masks and use
the existing ground-level road-bridge generator, including bends on either
bank. They do not replace a bend with a straight bridgehead. Water-level and
bank grades provide the physical deck height; planned wide highway spans and
grade-separated crossings keep their raised decks. Shore trimming may remove
procedural street stubs but must not erase mapped narrow-road pavement.

## Field access

After enrichment, generated farmland can receive connected farm access lanes.
These reuse the existing linear `rural_road` dirt/gravel mapgen; farm building
and field tiles belonging to specials are preserved. Entries branch from
straight, ordinary rural roads, with a target spacing of 18 overmap tiles
(432 m) within an overmap. They avoid controlled-access highways, raised decks,
urban streets, water and mapped road shoulders. Short approaches may cross up
to three unclaimed field tiles. Internal routes stay in generated farmland,
prefer the margins of the regional parcels, and reject sampled
edges above 10% grade. A shared routing tree serves destinations in 16-by-24
tile (384-by-576 m) blocks, keeping access connected rather than filling every
field with a road grid. Local paved mouths reach the actual mapped centreline
when it differs from the overmap tile centre.

This is procedural access inferred from observed cropland, not a cadastral
survey or a newly imported farm-track dataset. Spacing, parcel boundaries and
lane widths are gameplay approximations. No isolated track network is added
where the generated fields have no suitable road entrance in the overmap.
The design follows the purpose, drainage and moderate-grade guidance in
[USDA NRCS Access Road 560 (2020)](https://www.nrcs.usda.gov/sites/default/files/2022-08/Access_Road_560_CPS_9_2020.pdf),
and the distinction between farm entrances and seasonal machinery field
entrances in [York Region's entrance guidance](https://www.york.ca/york-region/permits/road-use-and-road-sign-permits).
[Norfolk County's guidance](https://www.norfolkcounty.ca/council-administration-and-government/by-laws-and-policies/by-law-directory/entrance-by-law/)
also limits entries to those needed for field access, allowing additional
entries where natural obstructions prevent internal access. These sources
support the layout principles, not the game's exact spacing or geometry.

## Sources and licences

### Agricultural mosaics and shelterbelts

`north_america_agriculture.json` is a private, manually maintained configuration,
not a parcel survey. Crop density is interpolated between the four surrounding
atlas cell centres. A deterministic parcel mask turns that density into fields;
observed crop pockets remain eligible on otherwise poor ground. Unobserved
wetland, shallow bedrock and permafrost do not become fields through smoothing.
Existing special/building quotas and mapped road reservations are unchanged.

The regional styles reuse the original straight farmland mapgen with a consistent
row direction throughout each parcel. Grass headlands and the regional crop mask
shape the perimeter; edge/corner tiles do not rotate the rows through 90 degrees.
They include Canadian prairie broadacre and Red River ribbon lots, St Lawrence
ribbon lots, Great Lakes mixed fields, Corn Belt rectangles, Mississippi alluvial
blocks, New England small fields, Mid-Atlantic contour strips, Appalachian valley
fields, southeastern mosaics, Florida blocks, California valley blocks, Palouse
contours, High Plains/Columbia Basin pivot mosaics, Atlantic Canadian fields and
Mexican Gulf/highland/northern-valley styles. The supplied Lancaster example is
Mid-Atlantic, distinct from New England. Dimensions, regional bounding boxes,
angles and pivot fractions are procedural approximations; an eligible pivot
mosaic is not evidence that an individual real field is irrigated.

Local field margins retain grass headlands, wider water buffers and a variable
forest edge. Adjacent forest canopy thins over a short margin. Hilly contour
styles use DEM height bands for grass filter strips. The same margin/contour
pass applies to authored crop fields, including Isherwood, while preserving
their buildings, fences, non-plant furniture, access surfaces and mission layout.
Surviving crops keep their original seeds and seasonal/history metadata.

New shelterbelts reuse `special_forest_thick`; linear authored belts also adapt
to the regional tree/shrub palette. Field belts have one to three staggered rows,
windward placement, spaced internal lines where appropriate, and machinery gaps.
They do not occupy mapped road corridors. Prairie north/west boundaries follow
[Manitoba's soil-management guidance](https://www.gov.mb.ca/agriculture/environment/soil-management/soil-management-guide/soil-erosion.html);
Texas south/west placement follows [NRCS Texas 380](https://efotg.sc.egov.usda.gov/api/CPSFile/16613/380_TX_PS_Windbreak-Shelterbelt_Establishment_2008).
The [national NRCS 380 standard](https://www.nrcs.usda.gov/sites/default/files/2022-10/Windbreak-Shelterbelt_Establishment_380_NHCP_CPS_2021.pdf)
and [stripcropping standard](https://www.nrcs.usda.gov/sites/default/files/2022-10/Stripcropping_585_CPS_Oct_2017.pdf)
support wind-oriented rows and contour conservation strips. Exact game spacing,
width and gaps are model choices, not engineering measurements.

Shelterbelt statistics weight the chance of a generated parcel receiving a belt;
they are **not percentages of land converted to trees**. Canadian provincial
rates use the [2011 census table](https://www150.statcan.gc.ca/n1/en/pub/16-201-x/2014000/t009-eng.htm),
with Alberta and Manitoba updated to 2020 from their official 2021 census
articles (linked in the configuration); the other provinces deliberately retain
their older observation year. These include natural and planted windbreaks.
US occurrence weights combine the 2022 all-farm agroforestry proportion with
the 2021 survey's conditional share reporting windbreaks. These are different
surveys and definitions, so the product is a modelling inference, not a measured
state windbreak coverage estimate. State agroforestry rates absent from the
consulted publication use the national baseline, and disclosure-suppressed
conditional rates use the national conditional baseline rather than zero.
Sources: [Kellerman et al., 2025](https://doi.org/10.1007/s10457-024-01096-2)
and [Smith et al., 2026, Figure 2](https://doi.org/10.1007/s10457-026-01478-8).
Canada/US values are not directly comparable land-cover measurements.
No new Mexican occurrence rate is invented: existing belts receive the regional
layout treatment, while extra planted belts await comparable coverage data.
Mexican planting guidance and all observation years remain in the configuration.

The [NASA High Plains imagery explanation](https://science.nasa.gov/missions/landsat/the-shifting-irrigation-patterns-of-the-us-high-plains-aquifer/)
supports the circular-field variant, and [NPS New England landscape history](https://home.nps.gov/articles/000/stone-walls-of-minute-man.htm)
supports the small-field/woodland-edge distinction. User-supplied satellite
examples inform the regional morphology; the configuration does not claim
cadastral accuracy. Existing generated maps are not rewritten.

- **Canada1Water Depth to Bedrock v1**, NRCan/GSC and Aquanty, 2025,
  [record and 500 m WGS84 GeoTIFF](https://doi.org/10.5281/zenodo.17807526),
  CC BY 4.0. Input MD5: `72cfb1eee45406acd868a7384884e23e`.
- **Surficial geology of Canada**, GSC, 1:5,000,000,
  [catalogue](https://open.canada.ca/data/en/dataset/317ebf06-e053-b10f-6092-bfe0c1af8703),
  [publication](https://doi.org/10.4095/295462), Open Government Licence – Canada.
  [Polygon service](https://maps-cartes.services.geo.ca/server_serveur/rest/services/NRCan/gsc_surficial_geology_en/MapServer/3).
- **Canadian Wetland Inventory Map v3A**, NRCan, 2022 imagery,
  [catalogue](https://open.canada.ca/data/en/dataset/87127901-bd6d-46de-9142-e1362d980174),
  Open Government Licence – Canada. This is the national remotely classified
  CWIM product, not the partially covered CNWI vector compilation.
  [Classification COG](https://datacube-prod-data-public.s3.ca-central-1.amazonaws.com/store/land/wetlands/wetland-inventory/canadian-wetland-inventory-v3a-classification.tif).
  Classes: 0 non-wetland, 1 bog, 2 fen, 3 swamp, 4 marsh, 5 water, 15 no data.
- **Land Cover of Canada 2020**, NRCan/NALCMS, Open Government Licence – Canada,
  [STAC collection](https://datacube.services.geo.ca/stac/api/collections/landcover),
  [classification COG](https://datacube-prod-data-public.s3.ca-central-1.amazonaws.com/store/land/landcover/landcover-2020-classification.tif).
  Class 15 is cropland; 0 is no coverage.
- **North American Land Cover 2010, 250 m**, CEC/NALCMS,
  [dataset](https://www.cec.org/north-american-environmental-atlas/land-cover-2010-modis-250m/),
  [USFS service](https://imagery.geoplatform.gov/iipp/rest/services/Vegetation/USFS_EDW_CEC_LandCoverOfNorthAmerica_2010_250m/ImageServer),
  [CEC reuse terms](https://www.cec.org/sites/default/atlas/).
- **Global Arable Land Fraction (GALF) 2020**, 1 km,
  [dataset and authorship](https://doi.org/10.5281/zenodo.17343790), CC BY 4.0.
  `GALF_2020.zip` MD5: `3bf03247d5ae943089ad62d194d5da26`.
  Float values are fractions from 0 to 1; the bake converts them to percent.
- Ecology follows [USDA Silvics: jack pine](https://research.fs.usda.gov/silvics/jack-pine)
  and [ECCC's Boreal Shield habitat assessment](https://www.canada.ca/en/environment-climate-change/services/species-risk-public-registry/publications/woodland-caribou-scientific-review/chapter-11.html).
  Existing CEC ecoregion and NSIDC permafrost attribution remains in
  [the ecology notes](north_america_ecology.md) and
  [the ground notes](north_america_ground_and_transport.md).

## Reproducing the bake

Python 3.12, NumPy 2.5.5, Rasterio 1.5.2, Shapely 2.2.0 and PyProj 3.8.0
were used. The generator itself requires NumPy and Rasterio.

Prepare one input directory:

1. Download the C1W GeoTIFF as `depth-to-bedrock.tif` and extract
   `GALF_2020.tif` from its ZIP.
2. Export all GSC polygon features to `surficial-geology.geojson`: `where=1=1`,
   `outFields=geology,label,OBJECTID`, `outSR=4326`, `f=geojson`,
   `maxAllowableOffset=0.01`, `returnGeometry=true`. Paginate at 1,000 records
   using `resultOffset`; this export contains 12,385 distinct OBJECTIDs.
3. Read the wetland COG with Rasterio nearest-neighbour `out_shape` of
   `(height // 128, width // 128)`. Save `wetlands-1280m.tif` with the original
   CRS, adjusted affine transform and no-data value 15.
4. Read the Canadian land-cover COG similarly at factor 32 as
   `canada-landcover-960m.tif`, retaining no-data value 0.
5. Export the USFS service to `landcover-north-america.tif`: bounding box
   `-180,11,-48,84`, `bboxSR=4326`, `imageSR=4326`, size `5280,2920`,
   `format=tiff`, `pixelType=U8`, `interpolation=RSP_NearestNeighbor`,
   `adjustAspectRatio=false`, `renderingRule={"rasterFunction":"None"}`,
   `f=image`.

Run `python tools/generate_north_america_substrate.py /path/to/inputs`.
`--check` compares output without writing. The four private raw atlases use
version 1, WGS84 cells at 0.025 degrees, and per-row `[count, character, ...]`
run-length encoding. The final grid is about 1–3 km, so source resolution must
not be confused with in-game positional accuracy. GALF fractions are averaged;
categorical geology, wetland and cover classes use nearest-neighbour sampling.
Atlas sources were accessed on 2026-12-11. Field-access guidance was consulted
on 2026-12-12.
