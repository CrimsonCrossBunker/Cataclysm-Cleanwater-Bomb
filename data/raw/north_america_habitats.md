# North American habitat profiles

The North America world uses `north_america_habitats.json` on top of the existing
CEC ecoregion grid and `north_america.elevation.gz`. No new raster is needed.
The profile pass only replaces open and forested wilderness outside the atlas
urban footprints. It leaves the road network, rivers, lakes, coastline, and
placed settlements and specials intact. It does not rewrite saved regions.

- `regions` matches existing CEC codes. An empty list allows local landmarks
  to span multiple ecoregions. `bounds` is west, south, east, north in degrees.
- `groves` entries are longitude, latitude and radius in kilometres.
  `corridor` uses longitude and latitude along an approximate axis, with a
  maximum distance in `corridor_width_km`. These describe broad areas, not
  surveyed boundaries. More specific profiles are listed first.
- Elevation and height relative to treeline may both restrict a profile.
  The treeline is interpolated between latitude and height pairs for each
  mountain system. `transition_m` mixes neighbouring cover types around the
  height limits using a repeatable map coordinate hash.
- `transition_km` feathers the horizontal edges of bounds, groves and corridors
  (default 3 km). Small groves and narrow corridors cap the fringe to retain a
  core. This does not widen the elevation transition or move the treeline.
- Field, forest and wetland map generation provide the base. The plant and
  ground palettes weight local species and cover. Existing water and furniture
  are retained. Canyon relief comes from the existing DEM; the canyon profiles
  add exposed rock, dry scrub, and rim woodland without carving another channel.
- Cloudberry and lingonberry follow the existing `fruit_climate` rules. Their
  degree days, water requirements, and storage life are game estimates; the
  calorie and vitamin values describe a 100 g serving.

## Additional woodland communities and foraging

The atlas also includes aspen parkland along the Canadian prairie margin and
Peace River country, southeastern longleaf pine savanna, inland western larch
mixed forest, Madrean pinyon-juniper woodland, and example eastern mesic
woodlands in the Ohio Valley and central Appalachians. Their bounds, corridors
and groves approximate broad occurrence, not surveyed present-day stands or
agricultural land-use boundaries. The two aspen footprints share one vegetation
palette and terrain ID. Existing climate, elevation and CEC restrictions still
apply. Western larch is represented as deciduous rather than evergreen.

Serviceberries, pawpaws, ripe American persimmons and Mexican pinyon nuts can be
harvested. Recipes prepare pawpaw pulp, pawpaw quick bread, persimmon pudding,
serviceberry compote, toasted pine nuts, and fruit leather from serviceberries,
cloudberries or lingonberries. Pawpaw preparation discards the skin and seeds.
Harvest yields, growth thresholds, water budgets, storage life and serving
nutrition are gameplay estimates. Pinyon cone maturation and irregular mast
years are simplified to the existing annual fruit-climate model.

New content uses existing terrain and item `looks_like` fallbacks. Changes affect
newly generated terrain; saved overmaps and local maps are not regenerated.

The fresh-fruit requirements include serviceberries, ripe persimmons (three
small fruits per standard fruit portion), and prepared pawpaw pulp. They feed
the existing drying, jam, juice, fruit wine, fruit leather and dessert chains.
Raw pawpaws first require removal of skin and seeds. Existing milkshakes and
ice creams accept the new fruits and the earlier northern berries; toasted
pine nuts work in the shared nut requirement, sandwiches and pesto.

Retail placement uses `north_america_supplies.json`: Canadian prairie and
British Columbia stock can include serviceberries and compote, selected Ohio
Valley states have rare pawpaws and pawpaw bread, and selected eastern states
have native persimmons and pudding. Northern berry leather and southwestern
or Mexican pine nuts enter packaged snack and dry-goods stock. Produce crates,
supermarkets, bakeries, home refrigerators and restaurant refrigerators keep
their ordinary stock alongside these low-weight regional additions. Placement
weights are gameplay estimates; a native range is not treated as evidence
that every local supermarket routinely sells a wild fruit.

References for these additions:

- [Minnesota DNR: Tallgrass Aspen Parkland](https://www.dnr.state.mn.us/biomes/tallgrass.html)
  describes the prairie and woodland mosaic.
- [USDA Forest Service: Longleaf pine savanna restoration](https://research.fs.usda.gov/treesearch/43573)
  describes the open canopy and fire-dependent grassy understory.
- [USDA Forest Service: Western larch](https://research.fs.usda.gov/silvics/western-larch)
  gives its inland distribution and associated conifers.
- USDA Forest Service reviews of [Mexican pinyon](https://research.fs.usda.gov/feis/species-reviews/pincem)
  and [alligator juniper](https://research.fs.usda.gov/feis/species-reviews/jundep)
  describe their woodland communities and edible pinyon seeds.
- [North Dakota State University: Juneberry](https://www.ag.ndsu.edu/trees/treeinfo/juneberry/at_download/file)
  describes serviceberries eaten fresh or used in pies, jams and jellies.
- [Missouri Department of Conservation: Pawpaw](https://mdc.mo.gov/discover-nature/field-guide/pawpaw)
  and [persimmon](https://mdc.mo.gov/discover-nature/field-guide/persimmon)
  describe their fruits and habitats.
- [Purdue Extension: Pawpaw](https://www.extension.purdue.edu/foodlink/food.php?food=pawpaw)
  describes removing skin and seeds; [Kentucky State University: Recipes and Uses](https://www.kysu.edu/academics/college-ahnr/school-of-anr/pawpaw/recipes-and-uses.php)
  includes pawpaw bread and pulp-based cooking.
- [Government of Saskatchewan: Fruit production and processing](https://www.saskatchewan.ca/business/agriculture-natural-resources-and-industry/agribusiness-farmers-and-ranchers/crops-and-irrigation/horticultural-crops/fruit)
  describes fresh, frozen and processed serviceberry products;
  [Kentucky Department of Agriculture: Pawpaw production](https://www.kyagr.com/Ky-agriculture/AgNews/2026/Jessamine-County-orchard-growing-Kentuckys-native-fruit)
  describes local orchards and short shelf life.
- [Purdue Extension: Persimmons](https://www.purdue.edu/hla/sites/yardandgarden/wp-content/uploads/sites/2/2016/10/HO-108.pdf)
  includes a persimmon pudding recipe.

References used for the regions and species:

- [CEC: Terrestrial ecoregions of North America](https://www.cec.org/north-american-environmental-atlas/terrestrial-ecoregions-level-ii/)
- [NPS: Olympic temperate rain forests](https://www.nps.gov/olym/learn/nature/temperate-rain-forests.htm)
- [USDA Forest Service: Giant sequoia](https://research.fs.usda.gov/silvics/giant-sequoia)
  and [California State Parks: Coast redwood](https://www.parks.ca.gov/?page_id=22257)
- [USFWS: Great Dismal Swamp peat and forest communities](https://www.fws.gov/refuge/great-dismal-swamp/what-we-do)
- [NPS: Denali ecosystem](https://www.nps.gov/im/cakn/dena.htm)
  and [CONANP: Nevado de Toluca management program](https://simec.conanp.gob.mx/pdf_libro_pm/40_libro_pm.pdf)
- [NPS: Grand Canyon life zones](https://www.nps.gov/grca/learn/nature/naturalfeaturesandecosystems.htm),
  [NPS: Mojave plant communities](https://www.nps.gov/moja/learn/nature/plants.htm),
  and [USGS: Badlands ecology](https://www.usgs.gov/geology-and-ecology-of-national-parks/ecology-badlands-national-park)
- USDA Forest Service species reviews for [cloudberry](https://research.fs.usda.gov/feis/species-reviews/rubcha)
  and [lingonberry](https://research.fs.usda.gov/feis/species-reviews/vacvit);
  USDA [Alaska Native entries](https://www.ars.usda.gov/ARSUserFiles/80400525/Data/SR/SR28/reports/sr28fg35.pdf)
  for cloudberry energy; Norwegian Food Composition Table for [cloudberry](https://www.matvaretabellen.no/en/cloudberries-raw/)
  and [lingonberry](https://www.matvaretabellen.no/en/lingonberries-cowberries-raw/).
