# Landflux

A serial C++20 proof of concept for estimating how much precipitation evaporates, remains in storage or leaves the land as runoff. Each catchment advances one hour at a time. The model reports area-weighted daily and annual water budgets for each basin.

## Build and run

The [Python launcher](tools/lsm.py) reads hourly weather from `forcing.nc` and land inputs from `tables.h5`. It streams the four land tables and eight weather fields to C++, then writes the daily and annual budgets to `results.h5`. All transfers use pipes in memory.

Use Python 3.10 or newer, CMake 3.20 or newer and a C++20 compiler. The C++ engine uses only the standard library. Python handles both file formats with netCDF4, h5py and NumPy. Run these commands from the project root on Linux.

```sh
python3 -m venv "$HOME/.venvs/landflux"
source "$HOME/.venvs/landflux/bin/activate"
python -m pip install -r requirements.txt
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DPython3_EXECUTABLE="$(command -v python)"
cmake --build build
ctest --test-dir build --output-on-failure
./build/lsm --basin tn
```

| Basin code | Location | Catchments | Main contrast |
|---|---|---:|---|
| `tn` (default) | Little River, Tennessee | 143 | Humid forest |
| `ca` | Merced River, California | 239 | Mountain snow |
| `az` | Wet Bottom Creek, Arizona | 20 | Semi-arid conditions |

CMake records the selected interpreter in `build/lsm`. Reconfigure if you move the environment. The executable `lsm_engine` expects land and weather data on standard input. Use `build/lsm` to launch it.

Use `--basin all` for all three in sequence. The [data package](data/README.md) includes the four water years from October 2017 through September 2021. Use `--data DIR` for another input directory and `--output DIR` to keep experiments separate. Each run replaces the results file for the selected basin.

### Testing a source-only copy

A source-only archive omits the basin files. The same build and test commands run the land tests and a [one-catchment simulation](tests/pipeline.py) with temporary HDF5 and NetCDF files. The test checks the first hourly interval, the daily record and rejection of incorrect units and mismatched basins. Running `./build/lsm --basin tn` with the Tennessee weather record requires the full data package. CMake enables the additional basin tests when the data are present at configuration time.

### Data reuse

The [data guide](data/README.md#provenance-and-reuse) lists the source-specific public-domain, CC0 and NOAA reuse terms. The forcing files are modified NOAA extracts. Keep source credits and identify modifications when sharing data.

## Read the results

Open `output/tn/results.h5` and start with the `land_annual` dataset.

```python
import h5py

with h5py.File("output/tn/results.h5", "r") as results:
    print(results["land_annual"].dtype.names)
    print(results["land_annual"][:])
```

Each row covers October through September and reports a basin-average water budget in millimetres.

```text
residual = precipitation − actual evapotranspiration − runoff − change in storage
runoff   = surface runoff + interflow + baseflow
```

**Runoff is a depth of water generated across the land.** It cannot be compared directly with discharge measured at a gauge. The [roadmap](ROADMAP.md) describes how to make that comparison.

The `land_daily` dataset gives daily flux totals, end-of-day stores, mean net radiation in W/m² and the daily budget. Snowfall is included in precipitation. Melt transfers water out of snow storage. The columns `pet_mm`, `et_mm` and `swe_mm` give potential evapotranspiration, actual evapotranspiration and snow water equivalent. Dates follow the local calendars in the [data guide](data/README.md).

The run fails if the absolute annual residual exceeds the larger of 0.01% of precipitation and 10⁻⁸ mm. This checks conservation. Predictive skill remains an open question.

## Physical assumptions

- The [input reader](src/input.cpp) averages eight hourly meteorological fields from 64 zones per basin using each catchment’s overlap with the zones. Soil and land cover are averaged separately.
- The [hourly calculation](src/land.cpp) partitions precipitation linearly from snow at 0 °C to rain at 2 °C. Melt is 3 mm per positive degree-day. Rain interception capacity in mm equals the sum of vegetation and forest fractions.
- Bulk Penman–Monteith demand uses air temperature as a proxy for skin temperature and neglects ground heat storage. Available canopy and soil water limit actual evaporation. Net radiation is diagnostic.
- Plant-available water capacity comes from soil maps for 0–25 cm and 25–100 cm. Both layers start half full. Use `--initial-saturation` with a value from 0 to 1 to change this fraction. Other stores start empty.
- Infiltration decreases as the upper layer wets. Assumed rates for soil groups A through D are 25, 12, 5 and 2 mm/h respectively. Dual groups with D use 2 mm/h and soils with an unspecified group use 8 mm/h. Areas without mapped soil storage contribute direct runoff. Wet soil generates nonlinear interflow. Deep drainage feeds a groundwater store with a 30-day release timescale.

These parameter choices are uncalibrated. Tests exercise snowmelt, moisture limits, runoff, storage bounds, input coverage and water conservation across the three basins.

## License

The Landflux source code and original documentation are released under the [MIT License](LICENSE).

The accompanying datasets retain their respective source-specific licenses and reuse terms. See [Data provenance and reuse](data/README.md#provenance-and-reuse) for attribution, modifications and redistribution information.
