# Regional climate data

`us_stations.json` contains editable monthly normals from [NOAA NCEI U.S. Climate Normals, 1991–2020](https://www.ncei.noaa.gov/products/land-based-station/us-climate-normals). Each `source_station` is a CSV filename in the [NOAA monthly station archive](https://www.ncei.noaa.gov/data/normals-monthly/1991-2020/access/).

The Canadian and Mexican stations in `canada_mexico_stations.json` use the official [1981–2010 WMO Regional Association IV archives](https://www.ncei.noaa.gov/data/normals-old/WMO/1981-2010/RA-IV/). Each `WMO-` identifier matches a workbook station number. Canadian wet days use the workbook’s 1 mm threshold. The Mexican workbook uses 0.1 mm. Manzanillo’s workbook longitude omits the hemisphere and is interpreted as west.

The `ECCC-` entries add 1981–2010 airport normals for Calgary, Edmonton,
Saskatoon and Winnipeg from [Environment and Climate Change Canada](https://climate.weather.gc.ca/climate_normals/index_e.html).
Their identifiers are climate IDs. They include surveyed station elevations
and count days with at least 0.2 mm precipitation. Monthly totals can differ
slightly from published annual totals because of rounding.

The expanded set has 753 stations: 371 U.S., 328 Canadian and 54 Mexican.
The original 142 records retain their IDs and values. The additions are:

| File | Added stations | Official source and period |
| --- | ---: | --- |
| `us_stations_additional.data.lua` | 302 | NOAA NCEI monthly normals, 1991–2020 |
| `canada_stations_additional.data.lua` | 289 | ECCC Canadian composite-station normals, 1991–2020 |
| `mexico_stations_additional.data.lua` | 17 | CONAGUA/SMN station normals, 1991–2020 |
| `wmo_stations_additional.data.lua` | 3 | Mexican WMO station normals, 1991–2020 |

The U.S. selection prioritizes the Cascades' coast/interior contrast, including
Yakima, Ellensburg, Wenatchee, Pasco, Walla Walla and the Oregon interior.
It then fills gaps in the western mountains, plains, eastern states and Alaska.
Temperature and precipitation totals use NOAA's standard or representative
normals. Wet-day counts can also use provisional observed frequencies. Each
selected variable has all twelve months and at least ten contributing years
per month; estimated-only and missing values are excluded. Temperatures are
converted from Fahrenheit to Celsius, and precipitation from inches to mm.
U.S. wet days retain NOAA's 0.01-inch threshold.

Canadian additions cover all thirteen provinces and territories, including
the Pacific coast, interior British Columbia, the Arctic, Great Lakes and
Atlantic Canada. They come from the [ECCC Canada-wide bulk download](https://climate.weather.gc.ca/climate_normals/index_e.html),
using the daily minimum, daily maximum, precipitation and days with at least
0.2 mm precipitation rows. Only complete twelve-month records are included.
The official composite series can combine multiple nearby observing sites.
`source_station` records the province and composite name, while coordinates
and elevation use the first listed member in its official station inventory.
The province is part of the match because some composite names occur in more
than one province. The ECCC series can use as few as fifteen years of data.

The [SMN state catalogs](https://smn.conagua.gob.mx/es/climatologia/informacion-climatologica/normales-climatologicas-por-estado)
provide additional stations in Sonora, Baja California Sur, Sinaloa and
Chihuahua. These include Hermosillo, Ciudad Obregón, Cabo San Lucas and
Delicias. Each selected temperature, precipitation and published rainy-day
normal has twelve numeric months and at least twenty contributing years per
month. `SMN-1991-2020-` identifiers end in the five-digit station code used in
`Normales9120/<state>/nor9120_<code>.txt`. Rainy-day counts retain the source's
published definition; they are not converted to another threshold.

The three extra WMO stations are Torreón, Sombrerete and Ciudad Guzmán.
They use the [1991–2020 WMO primary-parameter archive](https://www.ncei.noaa.gov/products/wmo-climate-normals),
including its count of days with at least 1 mm precipitation. Their
`WMO-1991-2020-` identifiers end in the WMO number. Published missing-value
markers are excluded. Newly selected stations within 10 km of an existing
same-country record are omitted from the Canadian and Mexican additions.

These sources were retrieved on 2026-12-10. Statistical periods and wet-day
thresholds differ between source collections; no cross-period or threshold
adjustment is applied. Surveyed source elevations are included in the new
records. The precipitation-system labels are simulation assumptions inherited
month by month from the nearest original same-country station; they are not
measured attributes supplied by the climate archives.

The twelve rows run from January through December. Columns are the normal daily minimum and maximum in °C, the monthly precipitation in millimetres of water equivalent, the mean number of wet days (the U.S. threshold is 0.01 inches), and the prevailing precipitation system. Annual precipitation is the sum of the monthly values. To correct a station, keep its ID and edit the relevant row or coordinates.

The precipitation system is an editable simulation choice. Frontal events last longer, monsoon and convective showers favour the afternoon, and trade-wind showers have intermediate durations. The mean water budget comes from the station totals and wet-day counts. Bedford/Hanscom is predominantly frontal in the model with summer convection. The Southwest has a summer monsoon. Hawaiʻi includes windward trade-wind stations. See the [Massachusetts climate summary](https://statesummaries.ncics.org/chapter/ma/), [NWS Southwest monsoon overview](https://www.weather.gov/twc/Monsooninfo), and [NWS Hawaiʻi climate summary](https://www.weather.gov/hfo/climate_summary).

The native `regional_climate::at` lookup takes latitude and longitude in degrees and blends the nearest stations by distance. The stations cover Canada, Mexico, and all 50 U.S. states. Interpolation does not explicitly model mountain barriers; coverage remains coarse in some mountains and on individual islands. Atlas worlds use the current map coordinates for weather and daylight. The expanded station data also loads for existing worlds after restarting the game. Procedural worlds use the default surface weather generator's original Bedford/Hanscom anchor.
