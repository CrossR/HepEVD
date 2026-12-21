"""The public HepEVD functions that take data.

Each wraps the compiled core (_hepevd_impl), first converting the input with
_convert, so that lists, numpy arrays, torch tensors, DataFrames etc. all work.
"""

from __future__ import annotations

import inspect
from collections.abc import Iterable, Mapping, Sequence
from typing import Any, Optional, Union

from . import _convert
from . import _hepevd_impl as _impl

# Anything array-like: a list of lists, numpy array, torch tensor, ...
ArrayLike = Any
# Hits: an array-like of rows, or a table with named columns (pandas / polars
# DataFrame, pyarrow Table, numpy structured array, or a dict of columns).
HitsLike = Any
# Per-hit properties: {name: values}, or for tables, column names or True.
PropertiesLike = Union[Mapping[str, ArrayLike], Sequence[str], str, bool, None]

# Shared docstring parts, filled in by _fill_docs at the bottom of this file.
# <pdg> / <pdg_arg> / <xyz> vary between hits and MC hits.
_HITS_DOC = """
Hits can be given as either:

- An array-like of rows (a list of lists, numpy array, torch tensor, ...),
  with columns (x, y, z, energy<pdg>), then optionally (dimension, view):
  the HepEVD.HitDimension and HepEVD.HitType of each hit.<xyz>
- A table with named columns: a pandas / polars DataFrame, pyarrow Table,
  numpy structured array, or a dict of {name: column}. The columns used
  are x, y, z, energy (or e)<pdg>, and optionally dim and view, matched
  case-insensitively. Use `columns` to use other names. Without an energy
  column, the energy is 0. dim / view can be the enums, ints, or strings
  like "2D" / "3D" and "U" / "V" / "W". With a view but no dim column, hits
  in a U / V / W view are 2D.
"""

_PROPERTIES_DOC = """
properties: Extra per-hit values, which the UI can colour hits by.
    Either a {name: values} dict, with one value per hit, or, when
    the hits are a table, a list of column names, or True for every
    column not used for the position etc. Numbers are numeric
    properties. Bools, strings and pandas categoricals are categoric
    properties, with each distinct value becoming an integer code.
    Missing values (NaN, None) are skipped for that hit.
categoric: Names of properties to treat as categoric (each value is a
    category, e.g. a cluster ID), even though they are numbers.
columns: For tables, which column to use for each of x, y, z, energy,
    <pdg_arg>dim and view, e.g. {"energy": "charge"}.
"""


def _fill_docs(function: Any, **parts: str) -> None:
    """Replace each `{name}` line of a docstring with parts[name], at that line's indentation."""
    if function.__doc__ is None:  # Running with python -OO.
        return

    lines = []
    for line in inspect.cleandoc(function.__doc__).splitlines():
        name = line.strip()[1:-1]
        if line.strip().startswith("{") and name in parts:
            indent = line[: len(line) - len(line.lstrip())]
            lines += [indent + part if part else part for part in parts[name].strip("\n").splitlines()]
        else:
            lines.append(line)

    function.__doc__ = "\n".join(lines)


def set_geometry(geometry: Union[str, ArrayLike, Sequence[Any]]) -> None:
    """Set the detector geometry. This must be done first: it creates the server.

    Does nothing if the geometry is already set (use reset_server(reset_geo=True)
    first to change it).

    Args:
        geometry: One of:

            - The name of a predefined detector: see HepEVD.list_detectors().
            - An (N, 6) array-like of boxes: (x, y, z, x_width, y_width, z_width),
              with (x, y, z) the center, and the full widths.
            - A list of volumes: HepEVD.BoxVolume, HepEVD.TrapezoidVolume or
              HepEVD.Rectangle2DVolume objects.

    Example:
        >>> HepEVD.set_geometry("dunefd_1x2x6")
        >>> HepEVD.set_geometry([[0, 0, 0, 100, 100, 100]])
    """
    if not isinstance(geometry, str) and not isinstance(geometry, (list, tuple)):
        geometry = _convert.to_array(geometry)
    _impl.set_geometry(geometry)


def set_config(config: Optional[Mapping[str, Any]] = None, /, **options: Any) -> None:
    """Set top-level UI options, as a dict and / or keyword arguments.

    The options are:

    - show2D (default True): Show the 2D views.
    - show3D (default True): Show the 3D view.
    - showParticleMenu (default True): Show the particle menu.
    - disableMouseOver (default False): Turn off mouse-over highlighting.
    - hitColour (default "grey"): The default hit colour, as any CSS colour.
    - hitSize (default depends on 2D / 3D): The hit size.
    - hitOpacity (default 1.0): The hit opacity.

    The geometry must be set first.

    Example:
        >>> HepEVD.set_config(hitColour="white", show2D=False)
    """
    merged = dict(config or {})
    merged.update(options)
    _impl.set_config(merged)


def add_hits(
    hits: HitsLike,
    label: str = "",
    *,
    properties: PropertiesLike = None,
    categoric: Sequence[str] = (),
    columns: Optional[Mapping[str, str]] = None,
) -> None:
    """Add hits to the current state.

    {hits_doc}

    Args:
        hits: The hits, as above.
        label: A label for all of these hits.
        {properties_doc}

    Examples:
        >>> HepEVD.add_hits(np.random.rand(100, 4) * 100)
        >>> HepEVD.add_hits(df, properties=["score", "cluster"], categoric=["cluster"])
        >>> HepEVD.add_hits(points, properties={"score": scores})  # e.g. torch tensors
    """
    table, props, categoric_names = _convert.hit_table(hits, False, properties, categoric, columns)
    _impl.add_hits(table, label, props, categoric_names)


def add_mc(
    hits: HitsLike,
    label: str = "",
    *,
    properties: PropertiesLike = None,
    categoric: Sequence[str] = (),
    columns: Optional[Mapping[str, str]] = None,
) -> None:
    """Add MC (truth) hits to the current state. These are like hits, plus a PDG code.

    {hits_doc}

    Args:
        hits: The MC hits, as above.
        label: A label for all of these hits.
        {properties_doc}
    """
    table, props, categoric_names = _convert.hit_table(hits, True, properties, categoric, columns)
    _impl.add_mc(table, label, props, categoric_names)


def add_hit_properties(hit: ArrayLike, properties: Mapping[str, float], categoric: Sequence[str] = ()) -> None:
    """Add properties to a single hit that was already added.

    For many hits, it is far quicker to pass `properties` to add_hits (or
    add_particles) instead.

    Args:
        hit: The hit, as an (x, y, z, energy) row. This must exactly match a
            hit added with add_hits or add_particles. Any extra columns are ignored.
        properties: A {name: value} dict of numbers.
        categoric: Names of the properties that are categoric, rather than numeric.
    """
    _impl.add_hit_properties(_convert.to_array(hit), dict(properties), list(categoric))


class Particle(_impl.Particle):
    """A particle: a group of hits (e.g. a track, shower or cluster), plus metadata.

    The UI colours each particle's hits consistently, and can show the
    particle hierarchy. Build particles, set any metadata, link parents and
    children with add_child, then pass them to HepEVD.add_particles. Changes
    made after adding a particle have no effect.

    Args:
        hits: The particle's hits, in any of the formats add_hits takes.
        label: The particle's label, shown in the UI.
        properties: Per-hit properties, as for add_hits.
        categoric: Names of properties to treat as categoric, as for add_hits.
        columns: Column names, for tables, as for add_hits.

    Attributes:
        id: The unique ID of this particle.
        label: The label shown in the UI.
        primary: Is this a primary particle?
        interaction_type: A HepEVD.InteractionType (e.g. NEUTRINO, COSMIC).
        render_type: A HepEVD.RenderType: draw it as hits (PARTICLE), a TRACK or a SHOWER.
        parent_id / child_ids: The hierarchy. Use add_child to set it.
        n_hits / energy: The number of hits, and their total energy.

    Example:
        >>> muon = HepEVD.Particle(muon_hits, "Muon")
        >>> muon.primary = True
        >>> muon.render_type = HepEVD.RenderType.TRACK
        >>> muon.add_child(HepEVD.Particle(delta_ray_hits, "Delta ray"))
    """

    def __init__(
        self,
        hits: HitsLike,
        label: str = "",
        *,
        properties: PropertiesLike = None,
        categoric: Sequence[str] = (),
        columns: Optional[Mapping[str, str]] = None,
    ) -> None:
        table, props, categoric_names = _convert.hit_table(hits, False, properties, categoric, columns)
        super().__init__(table, label, props, categoric_names)

    @classmethod
    def _from_table(cls, table: Any, label: str, props: Optional[dict], categoric: list[str]) -> Particle:
        # Skips the input conversion, for already-converted tables.
        particle = cls.__new__(cls)
        _impl.Particle.__init__(particle, table, label, props, categoric)
        return particle


def make_particles(
    hits: HitsLike,
    ids: Union[ArrayLike, str],
    label: Optional[str] = None,
    *,
    noise_id: Any = -1,
    properties: PropertiesLike = None,
    categoric: Sequence[str] = (),
    columns: Optional[Mapping[str, str]] = None,
) -> dict[Any, Particle]:
    """Split hits into particles, using an ID for each hit (e.g. a cluster label).

    This is the shape of most clustering / instance segmentation output.

    Args:
        hits: All of the hits, in any of the formats add_hits takes.
        ids: The particle ID of each hit: an array-like, or for tables, a
            column name.
        label: The label for every particle. By default, each particle's ID.
        noise_id: Hits with this ID are not put in any particle (by default -1,
            as from DBSCAN). Use None to keep every hit.
        properties, categoric, columns: As for add_hits.

    Returns:
        A {id: Particle} dict, in sorted ID order. Set any metadata or
        hierarchy on these, then pass them to add_particles.

    Example:
        >>> particles = HepEVD.make_particles(df, ids="cluster")
        >>> particles[0].add_child(particles[1])
        >>> HepEVD.add_particles(particles.values())
    """
    np = _convert._numpy()

    if isinstance(ids, str):
        if not _convert.is_table(hits):
            raise TypeError("HepEVD: ids can only be a column name when the hits are a table, like a DataFrame")
        available = _convert.columns_of(hits)
        if ids not in available:
            raise KeyError(f"HepEVD: ID column '{ids}' is not in the table")
        exclude = [ids]
        ids = available[ids]
    else:
        exclude = []

    table, props, categoric_names = _convert.hit_table(hits, False, properties, categoric, columns, exclude)
    table = np.asarray(table, dtype=np.float64)
    props = {name: np.asarray(values, dtype=np.float64) for name, values in (props or {}).items()}
    ids = _convert.to_numpy(ids)

    if ids.ndim != 1 or len(ids) != len(table):
        raise ValueError(f"HepEVD: Expected one ID per hit ({len(table)}), not shape {ids.shape}")

    rows = np.arange(len(ids))
    if noise_id is not None and ids.dtype.kind in "iuf":
        rows = rows[ids != noise_id]

    rows = rows[np.argsort(ids[rows], kind="stable")]
    unique_ids, starts = np.unique(ids[rows], return_index=True)

    particles = {}
    for particle_id, particle_rows in zip(unique_ids.tolist(), np.split(rows, starts[1:])):
        particle_props = {name: values[particle_rows] for name, values in props.items()} or None
        particle_label = str(particle_id) if label is None else label
        particles[particle_id] = Particle._from_table(
            table[particle_rows], particle_label, particle_props, categoric_names
        )

    return particles


def add_particles(
    particles: Union[Iterable[Any], HitsLike],
    label: str = "",
    *,
    ids: Union[ArrayLike, str, None] = None,
    noise_id: Any = -1,
    properties: PropertiesLike = None,
    categoric: Sequence[str] = (),
    columns: Optional[Mapping[str, str]] = None,
) -> list[str]:
    """Add particles to the current state.

    Particles can be given as either:

    - A list of HepEVD.Particle objects, which can carry metadata and a
      hierarchy. See HepEVD.Particle and HepEVD.make_particles.
    - A list of particles' hits, each in any of the formats add_hits takes
      (or a 3D (particles, hits, columns) array).
    - All of the hits at once, plus `ids`: the particle ID of each hit (e.g. a
      cluster label). See make_particles, which this uses.

    Args:
        particles: The particles, as above.
        label: A label for the particles. Particle objects keep their own
            label, if they have one. With `ids`, by default each particle's
            label is its ID.
        ids: The particle ID of each hit, to split hits into particles.
        noise_id: With `ids`, hits with this ID are skipped (default -1).
        properties, categoric, columns: As for add_hits.

    Returns:
        The IDs of the added particles.

    Examples:
        >>> HepEVD.add_particles([hits_a, hits_b])
        >>> HepEVD.add_particles(df, ids="cluster")
        >>> HepEVD.add_particles(points, ids=model_output.argmax(dim=1))
    """
    if ids is not None:
        made = make_particles(
            particles,
            ids,
            label or None,
            noise_id=noise_id,
            properties=properties,
            categoric=categoric,
            columns=columns,
        )
        return _impl.add_particles(list(made.values()), label)

    if _convert.is_table(particles):
        raise TypeError(
            "HepEVD: To split one table of hits into particles, also pass ids= (the particle ID of each hit)"
        )

    if isinstance(particles, _impl.Particle):
        particles = [particles]

    built = [
        p
        if isinstance(p, _impl.Particle)
        else Particle(p, label, properties=properties, categoric=categoric, columns=columns)
        for p in particles
    ]
    return _impl.add_particles(built, label)


def add_markers(markers: Union[_impl.Marker, Iterable[_impl.Marker]]) -> None:
    """Add markers to the current state: HepEVD.Point, HepEVD.Line or HepEVD.Ring objects.

    Set any colours, labels and dimensions on the markers before adding them.

    Example:
        >>> vertex = HepEVD.Point([0, 0, 0])
        >>> vertex.colour = "red"
        >>> HepEVD.add_markers([vertex, HepEVD.Ring([0, 0, 0], 5, 10)])
    """
    if isinstance(markers, _impl.Marker):
        markers = [markers]
    _impl.add_markers(list(markers))


def add_image(image: ArrayLike, label: str = "") -> None:
    """Add a 2D monochrome image (e.g. wire vs time), shown in the UI's image menu.

    Args:
        image: A 2D array-like of pixel values, (rows, columns): a list of
            lists, numpy array, torch tensor, PIL image etc.
        label: The image's name in the UI.
    """
    _impl.add_image(_convert.to_array(image), label)


def add_light_detectors(detectors: ArrayLike, columns: Optional[Mapping[str, str]] = None) -> None:
    """Add light detectors (PMTs, SiPMs etc.) to the current state, as boxes.

    Detectors are drawn even if they never saw any light, so you can see where
    they all are. Detectors that have responses (see add_light) are added
    automatically, so this is only needed to also show the quiet ones.

    Args:
        detectors: Either an array-like of (x, y, z, x_width, y_width, z_width)
            rows, or a table with named columns: x, y, z, x_width (or dx),
            y_width, z_width. Positions are the box centres.
        columns: For tables, which column to use for each of x, y, z, x_width,
            y_width and z_width, e.g. {"x_width": "size_x"}.
    """
    _impl.add_light_detectors(_convert.light_table(detectors, False, columns))


def add_light(
    responses: ArrayLike, columns: Optional[Mapping[str, str]] = None, time_unit: str = "us"
) -> None:
    """Add light detector responses to the current state.

    Each response is a time and an amount of light (PE) seen by one detector.
    The UI shows the whole event, then lets you step or play through it in
    time bins. Detectors are boxes, and any with the same box (position and
    widths) are the same detector, so a detector with many responses just
    has many rows.

    Args:
        responses: Either an array-like of (x, y, z, x_width, y_width,
            z_width, time, pe) rows, or a table with named columns: x, y, z,
            x_width (or dx), y_width, z_width, time (or t), pe (or npe).
            Positions are the box centres.
        columns: For tables, which column to use for each of those names,
            e.g. {"pe": "n_photons"}.
        time_unit: The unit of the times, which the UI shows next to them
            ("us" for microseconds, by default; or "ns", "ms", ...).

    Examples:
        >>> HepEVD.add_light(np.array([[0, 10, 20, 5, 5, 5, 1.5, 12.0]]))
        >>> HepEVD.add_light(df, columns={"pe": "n_photons"})
    """
    _impl.add_light(_convert.light_table(responses, True, columns), time_unit)


def _per_item(values: Any, count: int, what: str) -> list[str]:
    """Strings for each of `count` items, from None (none), one value (for all of them) or a value each."""
    if values is None:
        return []
    if isinstance(values, str):
        return [values] * count

    result = [str(value) for value in values]
    if len(result) != count:
        raise ValueError(f"HepEVD: Got {len(result)} {what} for {count}")

    return result


def add_graph(
    nodes: ArrayLike,
    edges: ArrayLike,
    label: str = "",
    *,
    node_colours: Union[str, Sequence[str], None] = None,
    edge_colours: Union[str, Sequence[str], None] = None,
    ids: Optional[Sequence[Any]] = None,
) -> None:
    """Add a graph to the current state: nodes, and the edges between them.

    Nodes are points, in the view of their dimension and view (as hits are),
    and an edge is drawn when both its nodes are. Graphs can be big: tens of
    thousands of nodes and many more edges are fine.

    Args:
        nodes: An array-like of (x, y, z) rows, or (x, y, z, dimension, view)
            rows (the HepEVD.HitDimension and HepEVD.HitType of each node).
        edges: An array-like of (source, target) rows, each an index into
            the nodes.
        label: The graph's name in the UI, where it can be shown or hidden.
        node_colours: A colour for each node, or one colour for all of them.
            Any CSS colour: "red", "#ff8800", "rgb(0, 128, 255)".
        edge_colours: The same, for the edges.
        ids: An ID for each node, such as the ID of the particle or cluster
            it stands for.

    Example:
        >>> nodes = [[0, 0, 0], [10, 0, 0], [10, 10, 0]]
        >>> edges = [[0, 1], [1, 2]]
        >>> HepEVD.add_graph(nodes, edges, "Similarity", edge_colours=["red", "blue"])
    """
    node_table = _convert.to_array(nodes)
    edge_table = _convert.to_array(edges)

    _impl.add_graph(
        node_table,
        edge_table,
        _per_item(node_colours, len(node_table), "node colours"),
        _per_item(edge_colours, len(edge_table), "edge colours"),
        _per_item(ids, len(node_table), "node IDs"),
        label,
    )


# Fill in the shared parts of the docstrings.
for _function, _mc in ((add_hits, False), (add_mc, True)):
    _fill_docs(
        _function,
        hits_doc=_HITS_DOC.replace("<pdg>", ", pdg" if _mc else "").replace(
            "<xyz>", "" if _mc else "\n  With only (x, y, z) columns, the energy is 0."
        ),
        properties_doc=_PROPERTIES_DOC.replace("<pdg_arg>", "pdg, " if _mc else ""),
    )
