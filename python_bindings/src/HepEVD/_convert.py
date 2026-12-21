"""Turn the array and table types people already have into what the compiled core reads.

The core reads lists, tuples and numpy-like arrays (via nanobind, which also
takes CPU torch / jax / tensorflow arrays). Everything else is converted here:

- Tables with named columns: pandas / polars DataFrames, pyarrow Tables,
  numpy structured arrays and dicts of columns.
- torch tensors that need gradients, or that live on a GPU, and cupy arrays.
- Anything else numpy can read (pandas Series, awkward arrays, PIL images...).

numpy is imported lazily, so plain lists keep working without it.
"""

from __future__ import annotations

import math
from collections.abc import Mapping, Sequence
from typing import Any, Optional

from . import _hepevd_impl as _impl

# The column names recognised in tables, matched case-insensitively.
# Anything else can be mapped with the `columns=` argument.
COLUMN_ALIASES: dict[str, tuple[str, ...]] = {
    "x": ("x",),
    "y": ("y",),
    "z": ("z",),
    "energy": ("energy", "e"),
    "pdg": ("pdg", "pdg_code", "pdgcode"),
    "dim": ("dim", "dimension", "hit_dim"),
    "view": ("view", "hit_type", "hittype"),
}

# The same, for the columns of light detector tables.
LIGHT_ALIASES: dict[str, tuple[str, ...]] = {
    "x": ("x",),
    "y": ("y",),
    "z": ("z",),
    "x_width": ("x_width", "xwidth", "width_x", "dx"),
    "y_width": ("y_width", "ywidth", "width_y", "dy"),
    "z_width": ("z_width", "zwidth", "width_z", "dz"),
    "time": ("time", "t"),
    "pe": ("pe", "npe", "response", "photoelectrons"),
}

# Strings accepted in the dim / view columns, as well as the enum values or ints.
_DIM_NAMES = {
    "3D": _impl.HitDimension.THREE_D,
    "THREE_D": _impl.HitDimension.THREE_D,
    "2D": _impl.HitDimension.TWO_D,
    "TWO_D": _impl.HitDimension.TWO_D,
}
_VIEW_NAMES = {
    "GENERAL": _impl.HitType.GENERAL,
    "HIT": _impl.HitType.GENERAL,
    "3D": _impl.HitType.GENERAL,
    "U": _impl.HitType.TWO_D_U,
    "TWO_D_U": _impl.HitType.TWO_D_U,
    "V": _impl.HitType.TWO_D_V,
    "TWO_D_V": _impl.HitType.TWO_D_V,
    "W": _impl.HitType.TWO_D_W,
    "TWO_D_W": _impl.HitType.TWO_D_W,
}


def _numpy():
    try:
        import numpy
    except ImportError as e:  # pragma: no cover
        raise ImportError("HepEVD: numpy is needed to read this input type. Install it with `pip install numpy`.") from e
    return numpy


def _top_module(obj: Any) -> str:
    return type(obj).__module__.partition(".")[0]


def to_array(obj: Any) -> Any:
    """Return `obj` in a form the compiled core reads: a list, tuple or CPU array."""
    if obj is None or isinstance(obj, (list, tuple)):
        return obj

    module = _top_module(obj)

    if module == "numpy":
        return obj

    if module == "torch":
        import torch

        tensor = obj.detach().cpu()
        # numpy (and so nanobind's conversion) has no bfloat16.
        if tensor.dtype in (torch.float16, torch.bfloat16):
            tensor = tensor.float()
        return tensor.numpy() if _has_numpy() else tensor

    if module == "cupy":
        return obj.get()

    if hasattr(obj, "to_numpy"):  # pandas / polars Series, awkward arrays...
        return obj.to_numpy()

    return _numpy().asarray(obj)


def _has_numpy() -> bool:
    try:
        import numpy  # noqa: F401
    except ImportError:  # pragma: no cover
        return False
    return True


def to_numpy(obj: Any) -> Any:
    """Like to_array, but always a numpy array."""
    return _numpy().asarray(to_array(obj))


def is_table(obj: Any) -> bool:
    """Is `obj` a table with named columns (DataFrame, dict of columns, ...)?"""
    if isinstance(obj, Mapping):
        return True

    module = _top_module(obj)

    if module == "numpy":
        return getattr(obj.dtype, "names", None) is not None
    if module in ("pandas", "polars"):
        return hasattr(obj, "columns")  # A DataFrame, not a Series.
    if module == "pyarrow":
        return hasattr(obj, "column_names")

    return False


def columns_of(table: Any) -> dict[str, Any]:
    """The {name: column} dict for a table (see is_table)."""
    if isinstance(table, Mapping):
        return {str(name): values for name, values in table.items()}

    module = _top_module(table)

    if module == "numpy":
        return {name: table[name] for name in table.dtype.names}
    if module == "pyarrow":
        return {name: table.column(name).to_numpy() for name in table.column_names}

    return {str(name): table[name] for name in table.columns}


def _length(obj: Any) -> int:
    shape = getattr(obj, "shape", None)
    return int(shape[0]) if shape is not None else len(obj)


def _is_missing(value: Any) -> bool:
    if value is None:
        return True
    if isinstance(value, float):
        return math.isnan(value)
    # pandas.NA, pandas.NaT etc.
    return type(value).__name__ in ("NAType", "NaTType")


def property_column(values: Any) -> tuple[Any, bool]:
    """Convert one property column to numbers, and say if it is categoric.

    Numbers are numeric properties. Bools, strings and pandas categoricals are
    categoric: each distinct value becomes an integer code (sorted order).
    Missing values (None, NaN, pandas.NA) become NaN, which is skipped.
    """
    # Plain lists of numbers need nothing (and no numpy).
    if isinstance(values, (list, tuple)) and all(
        isinstance(v, (int, float)) and not isinstance(v, bool) for v in values
    ):
        return values, False

    np = _numpy()

    if _top_module(values) == "pandas":
        import pandas as pd

        dtype = values.dtype
        if isinstance(dtype, pd.CategoricalDtype):
            codes = values.cat.codes.to_numpy().astype(np.float64)
            codes[codes < 0] = np.nan
            return codes, True
        if pd.api.types.is_bool_dtype(dtype):
            return values.to_numpy(dtype=np.float64, na_value=np.nan), True
        if pd.api.types.is_numeric_dtype(dtype):
            return values.to_numpy(dtype=np.float64, na_value=np.nan), False

    array = to_numpy(values)

    if array.ndim != 1:
        raise ValueError(f"HepEVD: Each property must be 1D, with one value per hit, not shape {array.shape}")

    if array.dtype.kind == "b":
        return array.astype(np.float64), True
    if array.dtype.kind in "iuf":
        return array.astype(np.float64), False

    # Strings, or other objects: one code per distinct value.
    items = array.tolist()
    categories = sorted({v for v in items if not _is_missing(v)}, key=str)
    codes = {category: i for i, category in enumerate(categories)}
    return np.array([np.nan if _is_missing(v) else codes[v] for v in items], dtype=np.float64), True


def properties_dict(
    properties: Optional[Mapping[str, Any]], categoric: Sequence[str]
) -> tuple[Optional[dict[str, Any]], list[str]]:
    """Convert a {name: values} dict, returning it and the categoric names."""
    if properties is None:
        return None, list(categoric)

    if not isinstance(properties, Mapping):
        raise TypeError(
            "HepEVD: properties must be a {name: values} dict. "
            "Column names (or True) are only allowed when the hits are a table, like a DataFrame."
        )

    out = {}
    categoric_names = list(categoric)

    for name, values in properties.items():
        out[str(name)], is_categoric = property_column(values)
        if is_categoric and name not in categoric_names:
            categoric_names.append(str(name))

    return out, categoric_names


def _enum_column(values: Any, names: dict, enum_name: str) -> Any:
    """Convert a dim / view column (enum values, ints or strings) to floats."""
    np = _numpy()
    array = to_numpy(values)

    if array.dtype.kind in "biuf":
        return array.astype(np.float64)

    def convert(value):
        if isinstance(value, str):
            key = value.strip().upper().replace(" VIEW", "")
            if key not in names:
                raise ValueError(
                    f"HepEVD: Unknown {enum_name} value '{value}'. Use the HepEVD.{enum_name} enum, "
                    f"or one of: {', '.join(names)}"
                )
            return int(names[key])
        return int(value)

    return np.array([convert(v) for v in array.tolist()], dtype=np.float64)


def _find_column(
    available: dict[str, Any],
    canonical: str,
    columns: Optional[Mapping[str, str]],
    required: bool,
    aliases: Mapping[str, tuple[str, ...]] = COLUMN_ALIASES,
) -> Optional[str]:
    if columns and canonical in columns:
        name = columns[canonical]
        if name not in available:
            raise KeyError(f"HepEVD: Column '{name}' (given for '{canonical}') is not in the table")
        return name

    lower = {name.lower(): name for name in available}
    for alias in aliases[canonical]:
        if alias in lower:
            return lower[alias]

    if required:
        raise KeyError(
            f"HepEVD: No '{canonical}' column found in the table (columns are: {', '.join(available)}). "
            f"Pass columns={{'{canonical}': '<column name>'}} to say which column to use."
        )

    return None


def _table_hits(
    hits: Any,
    mc: bool,
    properties: Any,
    categoric: Sequence[str],
    columns: Optional[Mapping[str, str]],
    exclude: Sequence[str],
) -> tuple[Any, Optional[dict[str, Any]], list[str]]:
    np = _numpy()
    available = columns_of(hits)

    if not available:
        return [], None, list(categoric)

    def numeric(name):
        return to_numpy(available[name]).astype(np.float64)

    names = {
        canonical: _find_column(available, canonical, columns, required=canonical in ("x", "y", "z"))
        for canonical in COLUMN_ALIASES
    }

    if mc and names["pdg"] is None:
        _find_column(available, "pdg", columns, required=True)

    num_hits = _length(available[names["x"]])
    data = [numeric(names["x"]), numeric(names["y"]), numeric(names["z"])]
    data.append(numeric(names["energy"]) if names["energy"] else np.zeros(num_hits))

    if mc:
        data.append(numeric(names["pdg"]))

    if names["dim"] or names["view"]:
        view = (
            _enum_column(available[names["view"]], _VIEW_NAMES, "HitType")
            if names["view"]
            else np.full(num_hits, float(_impl.HitType.GENERAL))
        )
        # Without a dim column, a hit with a 2D view (U / V / W) is 2D.
        dim = (
            _enum_column(available[names["dim"]], _DIM_NAMES, "HitDimension")
            if names["dim"]
            else np.where(
                view == float(_impl.HitType.GENERAL),
                float(_impl.HitDimension.THREE_D),
                float(_impl.HitDimension.TWO_D),
            )
        )
        data += [dim, view]

    table = np.ascontiguousarray(np.column_stack(data), dtype=np.float64)

    # Properties can be given as column names, or True for every other column.
    if properties is True:
        used = {name for name in names.values() if name} | set(exclude)
        properties = [name for name in available if name not in used]
    elif isinstance(properties, str):
        properties = [properties]

    if properties is not None and not isinstance(properties, Mapping):
        missing = [name for name in properties if name not in available]
        if missing:
            raise KeyError(f"HepEVD: Property columns {missing} are not in the table")
        properties = {name: available[name] for name in properties}

    props, categoric_names = properties_dict(properties, categoric)
    return table, props, categoric_names


def _num_columns(hits: Any) -> Optional[int]:
    shape = getattr(hits, "shape", None)
    if shape is not None:
        return int(shape[1]) if len(shape) == 2 else None
    if len(hits) > 0 and hasattr(hits[0], "__len__"):
        return len(hits[0])
    return None


def hit_table(
    hits: Any,
    mc: bool = False,
    properties: Any = None,
    categoric: Sequence[str] = (),
    columns: Optional[Mapping[str, str]] = None,
    exclude: Sequence[str] = (),
) -> tuple[Any, Optional[dict[str, Any]], list[str]]:
    """Convert any supported hits input into (table, properties, categoric names).

    The table is in the core's format: rows of (x, y, z, energy[, pdg][, dim, view]).
    """
    if isinstance(categoric, str):
        categoric = [categoric]

    if is_table(hits):
        return _table_hits(hits, mc, properties, categoric, columns, exclude)

    if columns:
        raise TypeError("HepEVD: columns= can only be used when the hits are a table, like a DataFrame")

    hits = to_array(hits)

    # (x, y, z) only: add a zero energy column.
    if not mc and _num_columns(hits) == 3:
        if isinstance(hits, (list, tuple)):
            hits = [[*row, 0.0] for row in hits]
        else:
            np = _numpy()
            hits = np.asarray(hits, dtype=np.float64)
            hits = np.column_stack((hits, np.zeros(len(hits))))

    props, categoric_names = properties_dict(properties, categoric)
    return hits, props, categoric_names


def light_table(light: Any, responses: bool, columns: Optional[Mapping[str, str]] = None) -> Any:
    """Turn light detectors (or their responses) into the table rows the core reads.

    The rows are (x, y, z, x_width, y_width, z_width), then (time, pe) for responses.
    Tables are read by column name (see LIGHT_ALIASES), anything else is
    passed to the core as rows.
    """
    if not is_table(light):
        return to_array(light)

    np = _numpy()
    available = columns_of(light)
    wanted = list(LIGHT_ALIASES) if responses else ["x", "y", "z", "x_width", "y_width", "z_width"]

    def find(canonical: str) -> str:
        name = _find_column(available, canonical, columns, required=False, aliases=LIGHT_ALIASES)
        if name is None:
            raise KeyError(
                f"HepEVD: No '{canonical}' column found in the table (columns are: {', '.join(available)}). "
                f"Pass columns={{'{canonical}': '<column name>'}} to say which column to use."
            )
        return name

    data = [to_numpy(available[find(name)]).astype(np.float64) for name in wanted]

    return np.ascontiguousarray(np.column_stack(data), dtype=np.float64)
