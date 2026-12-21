# Prototype data • 18 December 2026

The three basin folders contain independent, offline inputs for water years 2018–2021. All are derived extracts. A run requires `forcing.nc` and four land tables in `tables.h5` per basin. The other tables, spatial layers and the Montana field observations support the research roadmap.

| Folder | Gauge | Purpose | Mapped / gauge area in km² | Reaches | Confluences / splits |
|---|---|---|---:|---:|---:|
| tn | Little River above Townsend • 03497300 | Storms and sustained baseflow | 274.50 / 274.54 | 143 | 69 / 2 |
| ca | Merced River at Happy Isles • 11264500 | Snow accumulation and melt | 468.13 / 468.79 | 245 | 72 / 1 |
| az | Wet Bottom Creek near Childs • 09508300 | Disconnected flow and dry channels | 94.02 / 94.28 | 20 | 8 / 0 |

## HDF5 layout

Each `tables.h5` file carries a `basin` code and the schema identifier `landflux.tables.v1`. Table names below refer to datasets at its root unless a group is specified. The tables are one-dimensional arrays of records with named fields. Text fields hold fixed-width UTF-8 bytes. Missing text is empty and missing measurements are NaN. Integer identifiers are stored as int64.

```python
import h5py

with h5py.File("data/tn/tables.h5", "r") as f:
    print(list(f))
    print(f["discharge_daily"].dtype.names)
    print(f["discharge_daily"][:3])
```

## Inputs to the land model

1. The [Python launcher](../tools/lsm.py) reads eight weather variables from `forcing.nc` in time and zone order. Zone coordinates are documented in `zones`. The time axis covers 1 October 2017 at 00 UTC through 1 October 2021 at 08 UTC, including padding for local days. There are 35,073 timestamps for 35,064 simulated hours plus boundary values. Precipitation in mm is the liquid equivalent accumulated over the preceding hour. Temperature (K), specific humidity (kg/kg), surface pressure (Pa), downward shortwave and longwave radiation (W/m²) and both wind components (m/s) retain their source verification times. The source heights are 2 m for temperature and humidity and 10 m for wind.
2. Match zone IDs to `weather_weights`. The land model uses COMID as a catchment identifier. It computes the area of each catchment by summing its zone intersections in m² and uses the fractions for weather averages.
3. Join `soil_weights` to `soil_units` on map unit key and average the capacities and infiltration rates by catchment. Weather and soil weights are separate area distributions. Joint intersections would be needed to resolve their spatial covariation.
4. Read vegetation and forest percentages from `land_cover` by COMID. The contributing catchment counts are 143, 239 and 20 for Tennessee, California and Arizona.

### NetCDF weather and the Python–C++ interface

The compressed NetCDF-4 files retain the original float32 zone averages. The dimensions are `time` and `zone`. The time coordinate is int64 in `seconds since 1970-01-01 00:00:00 UTC` on the proleptic Gregorian calendar. Zone IDs are unique int32 values. Run `(cd data && sha256sum -c SHA256SUMS)` from the full repository root to verify the delivered files.

| NetCDF variable | NOAA field | Units |
|---|---|---|
| `precipitation` | APCP_surface | mm per preceding hour |
| `air_temperature` | TMP_2maboveground | K |
| `specific_humidity` | SPFH_2maboveground | kg/kg |
| `surface_pressure` | PRES_surface | Pa |
| `longwave_down` | DLWRF_surface | W/m² |
| `shortwave_down` | DSWRF_surface | W/m² |
| `eastward_wind` | UGRD_10maboveground | m/s |
| `northward_wind` | VGRD_10maboveground | m/s |

Python checks the basin, schema, coordinates, weather dimensions, units and missing values. It sends one basin per process to standard input. The stream starts with the eight ASCII bytes `LFLUX002`, two uint32 counts (hours and zones), the first UTC timestamp (int64) and the zone IDs (int32). Each land table below begins with a uint32 row count. The launcher selects columns by name in the order specified in [LAND_TABLES](../tools/lsm.py).

| Table | Fields in stream order |
|---|---|
| `land_cover` | COMID (int32), nine 2019 cover percentages (float64) for deciduous, mixed and evergreen forest, shrub, grass, crops, hay, woody and herbaceous wetlands |
| `soil_units` | Map unit key (int32), storage to 25 and 100 cm (float64), hydrologic group (three bytes, zero padded) |
| `soil_weights` | COMID and map unit key (int32), fraction (float64) |
| `weather_weights` | COMID and zone (int32), area and fraction (float64) |

Eight float32 weather arrays follow in the weather table order, with zone varying fastest. All numbers are little-endian without padding. The [C++ reader](../src/input.cpp) checks the header, sizes, weights, zone IDs, physical ranges and end of stream. It accepts up to 2²⁴ samples per field. After simulation, the engine returns the two budgets on standard output as tab-separated rows with a blank line between tables. Python stores them in `results.h5` under schema `landflux.results.v1`.

## Data reserved for future routing and evaluation

The planned network will use `reaches`, joined on COMID. Six Merced records have no contributing area. A zero downstream ID marks the outlet and a nonzero secondary ID indicates a split. The observations do not specify diversion fractions. The two Tennessee split IDs are 22130885 and 22130663. The California split is 21609547.

`discharge_daily` contains approved daily mean flow in m³/s on gauge dates, including estimates. Retain the qualifier field. Station metadata are in `gauge.geojson`. NaN observations denote gaps. A reported zero is a valid observation.

### Native precipitation tables

The `native_precipitation` group in each basin’s `tables.h5` supports independent checks of spatial aggregation. The model uses the zone precipitation in `forcing.nc` for simulation.

- `cells` gives cell and zone IDs, coordinates in degrees and in-basin areas in m². Its row order defines the columns in `precipitation`.
- `utc_epoch_seconds` records 35,073 hour endings in UTC, including nine boundary values.
- `precipitation` is an int16 matrix with one row per hour and one column per cell (183 in Arizona, 764 in California and 451 in Tennessee). Multiply the stored values by the dataset’s `scale_factor` attribute (0.10000000149011612) once to obtain millimetres during the preceding hour.

## What was checked

- **Weather.** Native cells intersecting each basin were assigned to 64 zones by area-weighted clustering of eastings and northings in km and mean elevation divided by 150 m, using a fixed seed of 42 and 20 initializations. The zones may cross tributary boundaries. Intersections retain the area of each zone draining to each reach. Elevation comes from the 1 arc-second USGS terrain model. Tiny edge cells with no pixel center inside the basin use a representative point. See `weather_cells` for the source centers, in-basin areas, elevations and zone IDs. In these reference tables and the `native_precipitation/cells` datasets, coordinates are rounded to six decimal places in degrees, areas to 0.01 m² and elevations where present to 0.01 m. The model uses the original weights in `weather_weights`.
- **Aggregation.** `forcing_check` records source and delivered extrema, missing counts and maximum absolute hourly error in the area-weighted basin mean. `aggregation.json` reports hourly precipitation maxima and area-weighted temperature error against the native grid. A peak over all cells and hours can occur at a different location or time after averaging. The phase diagnostic weights each cell and hour by its in-basin area and native precipitation amount. It reports the fraction of total precipitation for which the cell and its zone fall on different sides of 273.15 K using a strict below-freezing test. Merced cell 559 has a temperature flag in the JSON file. Use the native rainfall data to test extreme events. They represent the same rainfall as the zone values.
- **Water totals.** `annual_check` compares precipitation with observed discharge integrated over the mapped basin. The day boundaries used here follow the station timezone flags, fixed UTC−5 in Tennessee, fixed UTC−7 in Arizona and Pacific civil time in California. These are plausibility checks. Evaporation, changes in storage, snow undercatch and interbasin flows can affect the ratio.
- **Network.** USGS upstream navigation defined the reach set. NHDPlus V2 primary and minor downstream links were verified against node topology. All reaches lead to the gauge through an acyclic network. Station coordinates were projected onto the outlet flowline, shortening it by removing the downstream part. Snap offsets were 31, 30 and 12 m for TN, CA and AZ. Upstream local catchments are unchanged. Only the outlet catchment was intersected with the GAGES-II boundary, an approximation to delineation at the gauge. Areas and line lengths use the CONUS Albers projection EPSG 5070. The GeoJSON files use longitude and latitude. Six Merced slopes are unavailable and stored as NaN. California has 66 artificial paths, including paths through water bodies. Reservoirs, lake delays, withdrawals and channel cross sections require separate assessment. EPA’s catchment screening returned zero mapped dam and canal density here. That does not rule out water management.
- **Soils.** All contributing areas intersect soil polygons. `soil_sources` identifies survey versions. `soil_units` gives map-unit plant-available water storage in cm of water to 25, 50, 100 and 150 cm depth. The corresponding fields are `available_water_storage025_wta`, `available_water_storage050_wta`, `available_water_storage0100_wta` and `available_water_storage0150_wta`. The minimum reported bedrock depth is in cm. NaN indicates an unknown measurement. The 100 cm field is present on 99.995%, 93.345% and 100% of TN, CA and AZ. The gaps are mapped rock, rubble or water-related units. Represent these explicitly. Minimum bedrock depth is present on only 79.6%, 11.5% and 90.1% respectively. `soil_horizons` links map unit, component and horizon. Depths are in cm, texture and component shares in percent, available water capacity in cm/cm, saturated conductivity in µm/s and bulk density in g/cm³. Sort by component and top depth before integrating. Arizona has only three map units, so fine-scale contrasts are poorly resolved.
- **Land cover.** `land_cover` contains 16 NLCD 2019 percentages for every contributing catchment, from EPA StreamCat. Totals can vary from 100% by up to 0.02 percentage points due to rounding. These are whole local catchment summaries, including for the partially clipped outlet. Classes are barren (bl), evergreen (conif), deciduous (decid), mixed forest (mxfst), grass (grs), shrub (shrb), crops (crop), pasture (hay), ice (ice), open water (ow), herbaceous and woody wetlands (hbwet, wdwet), and developed open, low, medium and high intensity (urbop, urblo, urbmd, urbhi).

## Field observations for future exchange studies

`event` includes river stage in metres above the local gauge datum for 4–10 February 2020 UTC. Tennessee also includes discharge and intermittent depth readings from well 353922083345600. The well has a separate `well_daily` dataset with 1,456 dates. It is about 22 m from the mapped river but 11.6 km from the outlet gauge. Its depth and the outlet stage have different reference levels. Do not subtract these measurements.

The `bank_event` dataset in `mt/tables.h5` is a reach-scale experiment on the Big Hole River near Melrose, Montana. It includes 8,830 matched quarter-hour elevations in May–July 2011 from USGS 06025500 and streambank well 453136112420301. Both are in metres above NGVD 29 after conversion from feet. Two well values are estimated. Keep missing entries and flags. The [USGS study](https://pubs.usgs.gov/fs/2012/3054/fs2012-3054.pdf) describes the well about 9 m from the river in sand and gravel. The difference between well and river elevations ranges from −13.4 to +16.2 cm. Positive values indicate potential flow toward the river, negative values toward the bank, assuming hydraulic connection. Treat values near zero cautiously. The difference alone does not measure flux or prove a causal effect. Use river elevation as forcing and hold well response out for testing. This separate site has no full basin forcing package.

## Provenance and reuse

`sources.json` records the retrieval date in `dataset_retrival_date`, the source requests and the original response hashes. Three soil map-unit requests use `post.query_template` to show the field names used in the distributed tables. To reproduce the original USDA request, rename `query_template` to `query` and replace each braced placeholder with the lowercase initials of “available water storage” followed by the depth digits (including the leading zero) and `wta`, without separators or braces. The remaining requests use their original field names. `aorc_sha256.txt` lists the SHA-256 hashes and object keys for the weather data and time chunks used. Live archives can change. `SHA256SUMS` covers the delivered data package.

- [NOAA AORC 1.1](https://registry.opendata.aws/noaa-nws-aorc/) accessed 18 December 2026. NOAA permits broad reuse. These are modified subsets and area averages. No endorsement is implied. The archive reports a masking issue, so checks apply only to the retrieved subset.
- [USGS water data](https://api.waterdata.usgs.gov/ogcapi/v1/openapi?f=json) identifies public-domain government work and refers to CC0. [NHDPlus V2](https://catalog.data.gov/dataset/national-hydrography-dataset-plus-nhdplus) is listed under CC0. The [USGS fabric service](https://api.water.usgs.gov/docs/fabric-pygeoapi/) provides the network, local catchments and [GAGES-II](https://www.usgs.gov/publications/gages-ii-geospatial-attributes-gages-evaluating-streamflow) boundaries. See [USGS data licensing](https://www.usgs.gov/data-management/data-licensing).
- [USGS 3DEP](https://data.usgs.gov/datacatalog/data/USGS%3A35f9c4d4-b113-4c8d-8691-47c428c29a5b) and [USDA SSURGO](https://catalog.data.gov/dataset/soil-survey-geographic-database-ssurgo) carry public-domain catalog designations.
- [EPA StreamCat](https://www.epa.gov/national-aquatic-resource-surveys/streamcat-dataset-readme) provides [2019 land cover summaries](https://www.epa.gov/national-aquatic-resource-surveys/streamcat-and-lakecat-updates) under [EPA data terms](https://pasteur.epa.gov/license/sciencehub-license.html). Cite Hill, Weber, Leibowitz, Olsen and Thornbrugh (2016), [The Stream-Catchment Dataset](https://doi.org/10.1111/1752-1688.12372).

Retain attribution and source-specific notices with redistributed extracts. Data carry their source terms independently of any future software license.
