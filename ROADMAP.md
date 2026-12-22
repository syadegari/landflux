# Roadmap for a coupled land surface and river model

**Current milestone · Serial land water balance.** The [proof of concept](README.md) computes hourly runoff from weather, soil and vegetation inputs. It reports daily and annual basin averages. The [data package](data/README.md) also includes network geometry and independent observations for future experiments.

**Research question.** When a river rises, does water entering its banks change later low flows and the water available to vegetation? To isolate this effect we will need independently runnable land and river modules, a common water budget and experiments that change only the direction of exchange.

The research opportunity is to test three ideas together. Can parameters transfer across spatial scales, can bank storage improve both well levels and streamflow, and can a workstation still run the model efficiently when backwater carries information upstream? Each experiment needs a simpler baseline and an independent physical check.

## Planned milestones and acceptance tests

Keep the serial land model runnable at every milestone. Use the same physical calculations in serial and parallel runs. Add each operating mode behind a separate test so that a change in routing, scheduling or feedback can be evaluated in isolation.

| Planned mode | Inputs and exchange | Acceptance test |
|---|---|---|
| Land only | Weather and land properties, with optional hourly runoff export | Preserve the current two-layer daily and annual budgets for all three basins. |
| River only | Network and saved hourly lateral inflows | Reproduce one-way discharge and channel storage without rerunning land physics or requiring observations. |
| One-way coupling | Pass land runoff directly to the river in memory | Match the land-only states and the river-only replay for the same initial conditions. |
| Two-way coupling | Exchange water between channels and connected banks at each coupling interval | Account for every transfer in both modules. Recover the one-way baseline when feedback is switched off. |

### 1. Establish a serial river model

Start with Little River. Build a directed graph from the downstream and secondary links in the `reaches` dataset in `tables.h5`. Check for cycles, duplicate identifiers, missing destinations and paths that fail to reach the gauge. Derive a topological ordering and retain channels with no local contributing area. Test chains, confluences and bifurcations independently.

Use one linear reservoir per reach. Start with travel time equal to length divided by an assumed velocity of 1 m/s. Integrate storage analytically for uniform hourly inflow. Route all upstream flow along the primary branch by default, retain local input on both branches and allow a configurable diversion fraction. Verify conservation for zero, partial and complete diversions. Write daily mean discharge by reach, outlet flow, channel storage and a river water budget.

Check a one-hour pulse against the analytical release and remaining storage in a single reach. Then split a pulse 75/25 and rejoin the branches. At every step, cumulative outlet volume plus the change in channel storage must equal cumulative lateral input. Test a dry network and a reach with no local inflow.

### 2. Connect land and river in one direction

Convert hourly local runoff depths to cubic metres using contributing area. Allocate each volume once using weights that sum to one. The land module will own snow, canopy, soil and groundwater. The river module will own channel storage. Begin with no external inflow and free outflow at the gauge.

For offline replay, store local inflow in a versioned NetCDF file as double-precision cubic metres per interval, indexed by COMID and the UTC hour ending each interval. Keep file handling in Python. Reject inconsistent units, identifiers, ordering or timestamps. Test a round trip with different write and read block sizes, including 23- and 25-hour local days.

Save daily and annual budgets for each module and the combined system. Track lateral input, outlet volume, mean discharge and channel storage separately. In the combined budget, cancel internal transfers and include changes in all stores. Require nonnegative storage and an absolute annual residual no larger than the greater of 0.01% of incoming water or 10⁻⁸ mm over the basin. Check all 12 basin-years.

### 3. Evaluate discharge independently

Run all three basins without supplying observed discharge to the model. Reserve water year 2018 for warm-up and compare initially empty and full soil stores. Score the next 1,096 days before tuning. Preserve gauge calendars, gaps, reported zeros and estimate flags. Produce daily comparison tables, monthly hydrographs and a separate hourly flood report.

- Report duration-weighted volume bias, daily Kling–Gupta efficiency (2009) and observed and simulated zero-flow days. Compare median ratios of consecutive daily flows on days when observed flow falls and remains positive. Count estimated observations, identify warm-up dates and leave undefined scores missing. Test the scoring code with exact matches, doubled flows and missing observations.
- For the Tennessee flood, integrate the four quarter-hour intervals in each hour using trapezoids. Require both endpoints and all interior observations. Compare peak magnitude and signed timing error on the 165 complete hours.
- In Arizona, test whether groundwater release sustains flow through observed dry periods. In California, separate errors in seasonal snowmelt timing from errors in annual runoff volume.
- Outlet records alone cannot identify internal routing errors. Investigate nested gauges downstream of Townsend and at Pohono Bridge on the Merced. Check drainage boundaries and record overlap before expanding the domains. Use longer independent records for climate and extreme-event comparisons.

### 4. Study workstation parallelism

Use OpenMP on a single workstation. Allow independent thread counts for the two modules, including either module running serially.

- **Land.** Distribute independent columns across threads. Keep each column's hourly updates in time order and combine basin totals in a fixed order. Compare static and dynamic scheduling as soil depth, layer count and snow cover change the cost of each column.
- **River.** Route independent reaches at the same topological level concurrently. Compare this with partitioning the graph by tributary and scheduling tasks as soon as upstream inputs arrive. Sum parent contributions in COMID order. For one-way routing, compare hourly synchronization with processing one local day of hourly values per reach. Verify that both schedules give identical hourly flows and final storage.

Generate synthetic networks in memory alongside the real basins. Start with a balanced 32,767-reach tree and 16 days of staggered hourly inflows. Vary main-stem length, tributary sizes, split frequency and per-reach cost. Compare equal reach counts with partitions weighted by measured work. Record the longest dependency chain, work per thread, time waiting at barriers and the number of links crossing partitions. Check conservation after each day.

Within one release build, require identical hourly outlet flows and daily land, reach and river values across serial, threaded and offline runs. Benchmark each module separately and the full four-year workflow including evaluation. Take the median of at least three warm-cache runs at 1, 2, 4 and 8 threads where available. Record hardware, compiler, wall time, peak memory, input and output time, speedup and parallel efficiency. Include threaded land with serial routing to find when synchronization outweighs the benefit on small basins.

### 5. Advance land physics and regionalization

**Arbitrary soil layers.** Let users specify any positive number of layers through strictly increasing depth boundaries. Preserve the 0–25 cm and 25–100 cm setup as the default. Integrate mapped soil horizons over each layer by depth overlap. Account for bedrock, unmapped depths and non-soil areas explicitly. Store moisture, temperature, root fractions and hydraulic properties by layer. Report storage and interlayer fluxes with their depths and units.

First generalize the existing water balance and reproduce the two-layer results. Exercise one, two, four and irregularly spaced layers under dry, saturated, frozen and intense-rainfall conditions. Check storage bounds, cancellation of fluxes across shared interfaces and whole-column conservation. Compare progressively finer grids on the same soil profile to quantify sensitivity to vertical resolution.

**Coupled heat and water transport.** Solve the surface energy balance with distinct vegetation and bare-soil fractions, dynamic surface resistance and root uptake. Introduce Richards flow, heat diffusion, freeze–thaw and a multilayer snow energy balance in separate steps. Check water and energy closure and snow timing before fitting parameters.

Derive parameters from soil and vegetation descriptors across resolutions. Test [parameter transfer](https://gmd.copernicus.org/articles/15/859/2022/) against native and aggregated precipitation, snow timing, evaporation and runoff. Use multi-objective calibration and hold out a basin. A good outlet fit can hide errors in the partition of water on land.

### 6. Resolve channel hydraulics and intermittent flow

Compare the reservoir baseline with kinematic and diffusive wave solvers. Obtain channel geometry and resolve missing slopes. Study stage, lake delays, floodplain storage, transmission losses, groundwater disconnection, drying and rewetting. Test zero-flow duration, flood timing and timestep sensitivity.

[Backwater](https://gmd.copernicus.org/articles/19/11419/2026/) carries information upstream. Evaluate adaptive hydraulic timesteps and parallel updates that calculate shared face fluxes from a common state and synchronize each substep. Measure the speed and conservation cost relative to downstream-only routing.

### 7. Test two-way exchange

Replace baseflow transfer on hydraulically connected banks with a single [head-dependent exchange](https://pubs.usgs.gov/sir/2012/5062/section4.html). When stage exceeds groundwater head, water can enter the bank. As the river falls, stored water can drain back. Limit each transfer by available water and receiving capacity, debit and credit the same volume and record exchange explicitly. Let water-table changes influence roots through capillary rise. Revisit the synchronization interval when feedback is active.

Synchronize both modules before either advances past the next exchange time. Compare explicit exchange with iteration within the interval when feedback is strong. Halve the coupling interval and check convergence of exchanged volume, peak stage and soil moisture. Test equal heads, controlled rising and falling stages, disconnected dry beds and unequal land and river areas.

Use the Montana observations for a reach-scale experiment. Then compare one-way and two-way runs under identical weather and parameters against independent stage and well measurements. The difficult part is separating bank storage from rainfall-driven recharge while conserving water across unequal land and river units.

## Prototype observations and inputs

The [USGS daily service](https://api.waterdata.usgs.gov/ogcapi/v1/collections/daily?f=html) returned **1,461 distinct approved daily means per gauge** from 1 October 2017 through 30 September 2021. The links below reproduce the discharge queries. Approved records can include estimates.

| Basin and gauge | What it tests | Estimated days |
|---|---|---:|
| [Little River above Townsend, Tennessee · 03497300][tn] | First basin. Storm response and sustained low flow in the Smoky Mountains | 20 |
| [Merced River at Happy Isles, California · 11264500][ca] | [Seasonal snow storage and spring melt timing](https://pubs.usgs.gov/circ/1999/circ1173/circ1173d/chapter03.html) | 4 |
| [Wet Bottom Creek near Childs, Arizona · 09508300][az] | [Intermittent flow](https://pubs.usgs.gov/circ/1999/circ1173/circ1173d/chapter01.html), with 617 days of reported zero discharge | 17 |

Daily means obscure flood timing. The [Little River flood of 4–10 February 2020][event] has 670 of 672 expected quarter-hour observations in UTC. Retain the two gaps. Compare hourly means on complete intervals and report the time of peak flow. Preserve all quality flags, convert ft³/s to m³/s, and align daily averages with each gauge’s reporting day.

| Source | What ships with the prototype | Reuse terms |
|---|---|---|
| [NOAA AORC 1.1](https://registry.opendata.aws/noaa-nws-aorc/) | Hourly precipitation, temperature, humidity, pressure, incoming shortwave and longwave radiation, and both wind components | NOAA permits broad reuse. Credit NOAA, identify aggregation and avoid implying endorsement. |
| [USGS Water Data](https://api.waterdata.usgs.gov/ogcapi/v1/openapi?f=json) | Daily discharge, event subset, site metadata and quality flags | API specification identifies public-domain work and links to CC0. |
| [NHDPlus V2](https://catalog.data.gov/dataset/national-hydrography-dataset-plus-nhdplus), [GAGES-II](https://www.usgs.gov/publications/gages-ii-geospatial-attributes-gages-evaluating-streamflow) and [3DEP](https://data.usgs.gov/datacatalog/data/USGS%3A35f9c4d4-b113-4c8d-8691-47c428c29a5b) | Connected reaches, local catchments, outlet clipping and elevation summaries | CC0 for NHDPlus V2 and public USGS data terms for the other layers |
| [EPA StreamCat](https://www.epa.gov/national-aquatic-resource-surveys/streamcat-dataset-readme) and [USDA SSURGO](https://catalog.data.gov/dataset/soil-survey-geographic-database-ssurgo) | NLCD 2019 land-cover percentages, soil horizons and plant-available water | [EPA public-domain terms](https://pasteur.epa.gov/license/sciencehub-license.html) and USDA public-domain designation |

Keep the [source records](data/sources.json) and attribution separate from a future software license. The packaged medium-resolution network shares identifiers with the land cover and catchment tables. Higher-resolution hydraulics will require more detailed channel geometry.

## Results of the data checks

**Weather passed the missing-value test.** All 392,256,432 native values across eight fields and 1,398 intersecting cells were present. The time axis includes nine boundary and timezone samples beyond the 35,064 simulation hours. This resolves the [NOAA masking concern](https://registry.opendata.aws/noaa-nws-aorc/) for these extracts only. One Merced edge cell reached 45.75 °C on 12 July 2021 at 00 UTC. That unusually high value remains flagged for comparison with independent weather observations.

| Basin | Reaches / splits | Drainage area error | Area with 1 m soil storage data | Maximum hourly rain, native → 64 zones |
|---|---:|---:|---:|---:|
| [Little River](data/tn/tables.h5) | 143 / 2 | −0.01% | 99.995% | 57.0 → 48.1 mm |
| [Merced](data/ca/tables.h5) | 245 / 1 | −0.14% | 93.35% | 34.4 → 23.5 mm |
| [Wet Bottom](data/az/tables.h5) | 20 / 0 | −0.28% | 100% | 33.2 → 32.8 mm |

**Aggregation matters.** Area-weighted hourly basin rainfall changed by less than 0.000001 mm, yet local peaks weakened. Keep native precipitation for storm testing. With a simple 0 °C rain–snow threshold, averaging temperature changed the phase assigned to 3.63% of Merced precipitation, compared with 0.27% in Tennessee and 0.60% in Arizona. This measures sensitivity to spatial averaging, independent of actual snow observations.

**Routing and soil limitations.** Every reach drains to its gauge without cycles. The three channel splits need explicit flow allocation. Six Merced slopes are missing. Soil polygons cover all three basins, but some rock, rubble and water units lack soil storage values. Arizona has only three mapped soil units. See the [data guide](data/README.md) for missing fields and approximations.

**Evidence for future exchange tests.** The Tennessee well lies about 11.6 km from the outlet gauge. Use the separate [Big Hole River experiment](data/mt/tables.h5) for a reach-scale test. The [USGS streambank study](https://pubs.usgs.gov/fs/2012/3054/fs2012-3054.pdf) provides a well about 9 m from the river. Across 8,830 matched measurements, the well level relative to the river varied from −13.4 to +16.2 cm. This supports tests of exchange direction and timing. Exchange volume and effects on vegetation remain unverified.

## Keeping the project under 500 MB

| Unpacked project, decimal MB | Approximate size |
|---|---:|
| NetCDF forcing for all three basins | 114.4 |
| HDF5 tables including native rainfall and observations | 2.5 |
| Spatial files, quality checks and provenance | 1.9 |
| Code, documentation, build, tests and daily and annual output | 1.7 |
| **Total after a local run** | **120.5** |

Keep the distributed project under **500,000,000 bytes** after a default run. Include the current source, data and generated files. Use `git archive --format=zip --prefix=landflux/ -o ../landflux-upload.zip HEAD` for a single upload without Git history or build products. Each HDF5 input file is under 1.2 MB. Land and weather data pass through memory without a second copy on disk.

Track Git storage separately as new versions of the forcing data accumulate. Keep the Python environment outside the project. Recheck the budget before adding hourly exchange files and restarts.

Source preparation transferred approximately 14 GB of NOAA regional blocks. Only the basin subsets are retained in the project.

[tn]: https://api.waterdata.usgs.gov/ogcapi/v1/collections/daily/items?monitoring_location_id=USGS-03497300&parameter_code=00060&statistic_id=00003&time=2017-10-01/2021-09-30&limit=2000&f=csv
[ca]: https://api.waterdata.usgs.gov/ogcapi/v1/collections/daily/items?monitoring_location_id=USGS-11264500&parameter_code=00060&statistic_id=00003&time=2017-10-01/2021-09-30&limit=2000&f=csv
[az]: https://api.waterdata.usgs.gov/ogcapi/v1/collections/daily/items?monitoring_location_id=USGS-09508300&parameter_code=00060&statistic_id=00003&time=2017-10-01/2021-09-30&limit=2000&f=csv
[event]: https://api.waterdata.usgs.gov/ogcapi/v1/collections/continuous/items?monitoring_location_id=USGS-03497300&parameter_code=00060&time=2020-02-04T00:00:00Z/2020-02-10T23:59:59Z&limit=2000&f=csv
