"""Exercise the launcher and C++ water budget without the distributed basin files."""

from datetime import datetime, timezone
from pathlib import Path
import subprocess
import sys
import tempfile

import h5py
import netCDF4
import numpy as np


def make_inputs(basin):
    basin.mkdir()
    with h5py.File(basin / "tables.h5", "w") as f:
        f.attrs.update(schema="landflux.tables.v1", basin="tn")
        f["soil_units"] = np.array([(1, 4, 12, b"B")], dtype=[
            ("mukey", "i8"), ("available_water_storage025_wta", "f8"),
            ("available_water_storage0100_wta", "f8"), ("hydgrpdcd", "S3")])
        f["soil_weights"] = np.array([(1, 1, 1)], dtype=[
            ("comid", "i8"), ("mukey", "i8"), ("fraction", "f8")])
        f["weather_weights"] = np.array([(1, 7, 1000, 1)], dtype=[
            ("comid", "i8"), ("zone", "i8"), ("area_m2", "f8"), ("fraction", "f8")])
        cover = ["decid", "mxfst", "conif", "shrb", "grs", "crop", "hay", "wdwet", "hbwet"]
        dtype = [("comid", "i8")] + [(f"pct{name}2019cat", "f8") for name in cover]
        f["land_cover"] = np.array([(1, 0, 0, 0, 0, 100, 0, 0, 0, 0)], dtype=dtype)
    with netCDF4.Dataset(basin / "forcing.nc", "w") as ds:
        ds.createDimension("time", 35073)
        ds.createDimension("zone", 1)
        time = ds.createVariable("time", "i8", ("time",))
        time.units = "seconds since 1970-01-01 00:00:00 UTC"
        time.calendar = "proleptic_gregorian"
        first = int(datetime(2017, 10, 1, tzinfo=timezone.utc).timestamp())
        time[:] = first + np.arange(35073, dtype="i8") * 3600
        ds.createVariable("zone", "i4", ("zone",))[:] = [7]
        for name, units, value in [
            ("precipitation", "mm", 0), ("air_temperature", "K", 290),
            ("specific_humidity", "kg kg-1", 0.005), ("surface_pressure", "Pa", 95000),
            ("shortwave_down", "W m-2", 150), ("longwave_down", "W m-2", 300),
            ("eastward_wind", "m s-1", 2), ("northward_wind", "m s-1", -1),
        ]:
            var = ds.createVariable(name, "f4", ("time", "zone"))
            var.units = units
            var[:] = value
        # The first Tennessee day starts at 05 UTC. The first interval ends at 06 UTC.
        ds["precipitation"][5:7, 0] = [99, 12]


with tempfile.TemporaryDirectory() as temp:
    root = Path(temp)
    make_inputs(root / "tn")
    cmd = [sys.executable, sys.argv[1], "--engine", sys.argv[2], "--data", temp,
           "--output", str(root / "output")]
    subprocess.run(cmd, check=True)
    with h5py.File(root / "output/tn/results.h5", "r") as f:
        if list(f["land_annual"]["precip_mm"]) != [12, 0, 0, 0]:
            raise RuntimeError("Unexpected precipitation across the water-year boundaries")
        daily = f["land_daily"][:]
        if len(daily) != 1461 or daily[0]["date"] != b"2017-10-01" or daily[-1]["date"] != b"2021-09-30":
            raise RuntimeError("Unexpected daily record")
    with h5py.File(root / "tn/tables.h5", "r+") as f:
        f.attrs["basin"] = "ca"
    bad = subprocess.run(cmd, capture_output=True, text=True)
    if bad.returncode == 0 or "tables.h5" not in bad.stderr:
        raise RuntimeError("Mismatched basin was not reported")
    with h5py.File(root / "tn/tables.h5", "r+") as f:
        f.attrs["basin"] = "tn"
    with netCDF4.Dataset(root / "tn/forcing.nc", "r+") as ds:
        ds["air_temperature"].units = "degC"
    bad = subprocess.run(cmd, capture_output=True, text=True)
    if bad.returncode == 0 or "air_temperature" not in bad.stderr:
        raise RuntimeError("Incorrect temperature units were not reported")
