#!@Python3_EXECUTABLE@
"""Stream HDF5 land tables and NetCDF weather to the serial land model."""

import argparse
import io
from pathlib import Path
import struct
import subprocess

try:
    import h5py
    import netCDF4
    import numpy as np
except ImportError as error:
    raise SystemExit(f"{error}. Install the packages in requirements.txt with this interpreter.")


# Order and units match load_forcing in src/input.cpp.
FIELDS = (
    ("precipitation", "mm"),
    ("air_temperature", "K"),
    ("specific_humidity", "kg kg-1"),
    ("surface_pressure", "Pa"),
    ("longwave_down", "W m-2"),
    ("shortwave_down", "W m-2"),
    ("eastward_wind", "m s-1"),
    ("northward_wind", "m s-1"),
)
BASINS = ("tn", "ca", "az")


def array(ds, name, dims, dtype, units=None):
    var = ds.variables[name]
    if var.dimensions != dims or getattr(var, "units", None) != units:
        raise ValueError(f"{name}: expected axes {dims} and units {units}")
    values = var[:]
    if values.dtype.newbyteorder("<") != np.dtype(dtype) or np.ma.is_masked(values):
        raise ValueError(f"{name}: expected complete {dtype} values")
    return np.ascontiguousarray(values, dtype=dtype)


COVER = ("decid", "mxfst", "conif", "shrb", "grs", "crop", "hay", "wdwet", "hbwet")
LAND_TABLES = (
    ("land_cover", "<i9d", ("comid", *(f"pct{k}2019cat" for k in COVER))),
    ("soil_units", "<idd3s",
     ("mukey", "available_water_storage025_wta", "available_water_storage0100_wta", "hydgrpdcd")),
    ("soil_weights", "<iid", ("comid", "mukey", "fraction")),
    ("weather_weights", "<iidd", ("comid", "zone", "area_m2", "fraction")),
)


def stream_land(tables, pipe):
    for name, fmt, columns in LAND_TABLES:
        table = tables[name]
        if table.ndim != 1 or not 0 < len(table) <= 1_000_000:
            raise ValueError(f"{name}: invalid dimensions")
        record = struct.Struct(fmt)
        pipe.write(struct.pack("<I", len(table)))
        for row in table.fields(columns)[:]:
            if name == "soil_units" and len(row["hydgrpdcd"]) > 3:
                raise ValueError("Invalid soil group")
            pipe.write(record.pack(*row))


def stream(ds, tables, pipe):
    time = array(ds, "time", ("time",), "<i8", "seconds since 1970-01-01 00:00:00 UTC")
    zone = array(ds, "zone", ("zone",), "<i4")
    if (
        getattr(ds["time"], "calendar", "") != "proleptic_gregorian"
        or not time.size
        or time[0] % 3600
        or not np.all(np.diff(time) == 3600)
    ):
        raise ValueError("expected consecutive UTC hours on the proleptic Gregorian calendar")
    if not zone.size or np.unique(zone).size != zone.size:
        raise ValueError("expected unique zone IDs")
    if time.size * zone.size > 2**24:
        raise ValueError("more than 2^24 samples per field")
    pipe.write(struct.pack("<8sIIq", b"LFLUX002", time.size, zone.size, time[0]))
    pipe.write(zone)
    stream_land(tables, pipe)
    for name, units in FIELDS:
        pipe.write(array(ds, name, ("time", "zone"), "<f4", units))


def write_results(path, basin, saturation, result):
    daily, annual = result.decode("ascii").strip().split("\n\n")
    tables = {}
    for key, block, first_type in (("land_daily", daily, "S10"), ("land_annual", annual, "<i4")):
        header, body = block.split("\n", 1)
        names = header.split("\t")
        dtype = [(names[0], first_type)] + [(name, "<f8") for name in names[1:]]
        tables[key] = np.loadtxt(io.StringIO(body), dtype=dtype, delimiter="\t", ndmin=1)

    path.parent.mkdir(parents=True, exist_ok=True)
    with h5py.File(path, "w") as out:
        out.attrs.update(schema="landflux.results.v1", basin=basin, initial_saturation=saturation)
        for key, rows in tables.items():
            out.create_dataset(key, data=rows, compression="gzip", shuffle=True, fletcher32=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--basin", choices=(*BASINS, "all"), default="tn")
    parser.add_argument("--data", type=Path, default=Path("data"))
    parser.add_argument("--output", type=Path, default=Path("output"))
    parser.add_argument("--initial-saturation", type=float, default=0.5)
    parser.add_argument("--engine", type=Path, default=Path(__file__).with_name("lsm_engine"),
                        help="path to the compiled C++ engine")
    args = parser.parse_args()
    if not 0 <= args.initial_saturation <= 1:
        parser.error("--initial-saturation must be between 0 and 1")

    for basin in BASINS if args.basin == "all" else (args.basin,):
        path = args.data / basin
        command = [args.engine.resolve(), basin, str(args.initial_saturation)]
        try:
            with h5py.File(path / "tables.h5", "r") as tables, netCDF4.Dataset(path / "forcing.nc") as ds:
                if tables.attrs.get("schema") != "landflux.tables.v1" or tables.attrs.get("basin") != basin:
                    raise ValueError("tables.h5: unexpected schema or basin")
                with subprocess.Popen(command, stdin=subprocess.PIPE, stdout=subprocess.PIPE) as child:
                    # The engine consumes the entire input before emitting either budget.
                    with child.stdin:
                        stream(ds, tables, child.stdin)
                    result = child.stdout.read()
                if child.returncode:
                    return child.returncode
                # Input-only test engines consume the stream without returning budgets.
                if result:
                    output = args.output / basin / "results.h5"
                    write_results(output, basin, args.initial_saturation, result)
                    print(f"{basin} ({len(tables['land_cover'])} catchments) wrote {output}")
        except BrokenPipeError:
            return child.returncode or 1
        except (OSError, KeyError, ValueError, RuntimeError, TypeError, struct.error) as error:
            parser.exit(1, f"{path}: {error}\n")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
