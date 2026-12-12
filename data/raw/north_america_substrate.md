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
Surface organic, clay and coarse substrates reuse the existing soil families.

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
and town placement, in deterministic parcels scaled to the regional crop
fraction. The fields reuse Farm Mutable's three-by-four arrangement of existing
straight, turning and U-shaped farmland tiles and their existing mapgen/palettes.
No separate crop-row template is added. The withdrawn `na_cropland` IDs migrate
to existing farmland. No farm occurrence quota or building selection weight is raised.
Mapped cropland excludes the new rocky/wetland habitat overrides. Regional crop
selection uses the existing `regional_crop` mapgen contract.

Mapped road arms are retained during procedural street-stub cleanup. The atlas
reserves the full mapped pavement and shoulder footprint before campuses or
other specials choose their sites. Incompatible fixed and mutable special
footprints and blob spill cannot occupy those tiles. Explicit road connection
locations remain eligible. Local surface generation clears natural vegetation
from the pavement and shoulders, including natural loose items where a mapped
narrow road replaces non-road ground. The final wilderness/crop enrichment pass
also excludes reserved corridors. Procedural streams blocked by a reserved road
are treated as intentionally terminated rather than reporting an unresolved-join
JSON error; other unresolved placements retain their diagnostics.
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

## Sources and licences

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
All sources were accessed on 2026-12-11.
