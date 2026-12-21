# HepEVD - <a href="https://crossr.github.io/HepEVD/" alt="Contributors"><img src="https://img.shields.io/badge/Live_Demo-blue" /></a>

A web-based event display for particle physics events.

![image](https://github.com/CrossR/hep_evd/assets/10038688/badd2e8d-9a88-492f-8f1e-b41094af7e72)

These are the Python bindings for HepEVD. See https://github.com/CrossR/HepEVD/
for the underlying header-only C++ library, and the JavaScript that powers the
event display itself.

## Installation

```
pip install HepEVD
```

Or see [building from source](#building-from-source) below.

## Quick start

```python
import numpy as np
import HepEVD

# 1. Set the detector geometry. This creates the server, so must come first.
HepEVD.set_geometry("dunefd_1x2x6")

# 2. Add some data: rows of (x, y, z, energy).
hits = np.random.uniform(-300, 300, size=(1000, 4))
HepEVD.add_hits(hits)

# 3. Start the server, then open the printed address in a browser.
#    This blocks until you press Quit in the UI (or Ctrl+C).
HepEVD.start_server()
```

When working on a remote machine, forward the port (5555 by default), e.g.
`ssh -L 5555:localhost:5555 <host>`. Set `HEP_EVD_PORT` / `HEP_EVD_HOST` to
change the port or host.

## Input formats

Anything that takes hits accepts:

| Input | Example |
|---|---|
| Lists / tuples of rows | `[[x, y, z, energy], ...]` |
| numpy arrays (any dtype or layout) | `np.zeros((N, 4))` |
| torch tensors (any device, with or without gradients) | `model_output[:, :4]` |
| Other arrays: jax, cupy, awkward, ... | |
| pandas / polars DataFrames, pyarrow Tables | `df` |
| numpy structured arrays, or a dict of columns | `{"x": xs, "y": ys, "z": zs}` |

**Rows** have the columns `(x, y, z, energy)`, plus a PDG code for MC hits
(`add_mc`). Two optional columns can follow: the `HepEVD.HitDimension` and
`HepEVD.HitType` (view) of each hit. With only `(x, y, z)`, the energy is 0.

**Tables** use the columns named `x`, `y`, `z`, `energy` (or `e`), `pdg` for MC
hits, and optionally `dim` and `view`. Names are matched case-insensitively.
Map other names with `columns=`:

```python
HepEVD.add_hits(df, columns={"energy": "charge"})
```

`dim` / `view` can be the enums, ints, or strings such as `"2D"` and
`"U"` / `"V"` / `"W"`. If there's a `view` column but no `dim` column, hits
in a U / V / W view are treated as 2D.

## Hit properties

Give hits extra values, such as a network score or a cluster ID, and the UI can
colour by them. This is much faster than setting them hit by hit.

```python
HepEVD.add_hits(hits, properties={"score": scores, "cluster": cluster_ids}, categoric=["cluster"])

# For tables: list column names, or use True for every other column.
HepEVD.add_hits(df, properties=["score", "cluster"])
HepEVD.add_hits(df, properties=True)
```

Numbers become numeric properties, drawn with a continuous colour map. Bools,
strings and pandas categoricals become categoric properties, drawn with
distinct colours, and each distinct value becomes an integer code. If a number
is really a category, such as a cluster ID, list it in `categoric`. Missing
values (`NaN`, `None`) are skipped for that hit.

`HepEVD.add_hit_properties(hit, {"name": value})` can be used to set properties
on a single hit that has already been added, though can be slow.

## Particles

A particle is a group of hits, such as a track, shower or cluster. The UI
colours each one consistently, and can show the particle hierarchy.

For that reason, it can be used for any generic grouping of hits: clusters,
particles, hits that are related due to some analysis property etc.

Particles are also interactive in the UI, such that you can toggle them
on or off, and highlight a given particle and its children/parents.

```python
# From the output of a clustering, i.e. one ID per hit. Hits with ID -1 are
# treated as noise and skipped (change this with noise_id=).
HepEVD.add_particles(df, ids="cluster")
HepEVD.add_particles(points, ids=instance_labels)

# Or from a list of each particle's hits.
HepEVD.add_particles([muon_hits, proton_hits])
```

To set metadata and a hierarchy, build `HepEVD.Particle` objects first:

```python
muon = HepEVD.Particle(muon_hits, "Muon")
muon.primary = True
muon.interaction_type = HepEVD.InteractionType.NEUTRINO
muon.render_type = HepEVD.RenderType.TRACK
muon.set_vertices([HepEVD.Point([0, 0, 0])])

electron = HepEVD.Particle(electron_hits, "Michel electron")
muon.add_child(electron)

HepEVD.add_particles([muon, electron])
```

`HepEVD.make_particles(hits, ids)` splits hits by ID like `ids=` does, but
returns a `{id: Particle}` dict, so the particles can be edited first:

```python
particles = HepEVD.make_particles(df, ids="cluster")
for child_id, parent_id in parent_of.items():
    particles[parent_id].add_child(particles[child_id])
HepEVD.add_particles(particles.values())
```

Changes made to a particle after it's been added have no effect.

## Markers, images and MC truth

```python
vertex = HepEVD.Point([10, 20, 30])
vertex.colour = "red"
vertex.label = "Reco vertex"

HepEVD.add_markers([
    vertex,
    HepEVD.Line([0, 0, 0], [10, 20, 30]),
    HepEVD.Ring([10, 20, 30], inner=5, outer=10),
    HepEVD.Point([10, 0, 30], HepEVD.HitDimension.TWO_D, HepEVD.HitType.TWO_D_W),
])

# A 2D image (e.g. wire vs time), shown in the image menu.
HepEVD.add_image(adc_values, "Collection plane")

# Text shown in the UI. LaTeX is rendered.
HepEVD.set_mc_string("\\nu_e \\rightarrow e^- + p")
```

## Graphs

A graph is nodes and the edges between them. Nodes are points (as hits are),
and each edge is a pair of node indices. Both can have colours, which are any
CSS colour, and nodes can have IDs.

```python
nodes = [[0, 0, 0], [10, 0, 0], [10, 10, 0]]   # (x, y, z) rows.
edges = [[0, 1], [1, 2]]                       # (source, target) rows.

HepEVD.add_graph(
    nodes,
    edges,
    "Similarity",                              # Shown in the UI, to turn it on or off.
    node_colours="orange",                     # One colour for all, or one each.
    edge_colours=["red", "blue"],
    ids=["cluster_0", "cluster_1", "cluster_2"],
)
```

To colour by a value (such as a score), turn it into colours first, e.g. with
matplotlib's colour maps. Nodes can also be 2D, by using
(x, y, z, dimension, view) rows. An edge is only drawn when both of its nodes
are, so a graph can be shown in the views its nodes are in. Large graphs are
fine: tens of thousands of nodes and hundreds of thousands of edges.

## Light detectors

Light detectors (PMTs, SiPMs, ...) are boxes with a response over time. Each
row is one response of one detector: where it is, and when and how much light
(PE) it saw. Detectors with the same box are the same detector.

```python
# (x, y, z, x_width, y_width, z_width, time, pe), boxes centered on (x, y, z).
HepEVD.add_light(responses)

# Or a table with named columns (x, y, z, x_width, y_width, z_width, time, pe).
HepEVD.add_light(df, columns={"pe": "n_photons"})

# Times are in microseconds, unless you say otherwise.
HepEVD.add_light(responses_ns, time_unit="ns")

# Show the quiet detectors too, so you can see where they all are.
HepEVD.add_light_detectors(all_detectors)  # (x, y, z, x_width, y_width, z_width)
```

The 3D view shows the whole event by default (the light summed over time). A
bar at the bottom lets you step or play through time bins, change the bin
width, and switch between a log and linear colour scale.

## Geometry

```python
HepEVD.list_detectors()               # We ship with some common geometries.
HepEVD.set_geometry("protodune")

# Or boxes: (x, y, z, x_width, y_width, z_width), centered on (x, y, z).
HepEVD.set_geometry([[0, 0, 0, 100, 100, 100]])

# Or volume objects.
HepEVD.set_geometry([
    HepEVD.BoxVolume([0, 0, 0], 100, 100, 100),
    HepEVD.TrapezoidVolume(center, top_left, top_right, bottom_left, bottom_right),
])
```

## States

Save a state after each step, such as raw hits, then 2D clustering, then 3D
reconstruction, and switch between them in the UI:

```python
HepEVD.add_hits(raw_hits)
HepEVD.save_state("Raw")

HepEVD.add_particles(clusters, ids=cluster_ids)
HepEVD.save_state("Clustering")

HepEVD.start_server()
```

| Function | What it does |
|---|---|
| `save_state(name)` | Names the current state, and starts a new empty one. |
| `save_state(name, min_size=N)` | The same, but also starts the server once there are N states. This is useful in a loop. |
| `clear_state()` | Empties the current state. |
| `reset_server()` | Removes every state (e.g. for the next event). |
| `start_server(start_state=i)` | Opens on state `i`. By default, states are cleared once the server stops. |

## Config

```python
HepEVD.set_config(hitColour="white", hitSize=2, show2D=False)
```

The options are `show2D`, `show3D`, `showParticleMenu`, `disableMouseOver`,
`hitColour`, `hitSize` and `hitOpacity`. See `help(HepEVD.set_config)`.

Every function has a docstring with the full details: try
`help(HepEVD.add_hits)`. Type stubs are included too.

## Building from source

```
./get_extern_deps.sh

# We use a git submodule for nanobind, the Python / C++ bindings library.
git submodule update --init --recursive

# You may want to set up a Python venv first: https://docs.python.org/3/library/venv.html
python -m venv .venv
source .venv/bin/activate

# Build and install the bindings, from the top of the repo...
pip install .

# ...and try them out, with the example.
pip install numpy pandas
HEP_EVD_NO_DISPLAY=1 python example/test_python_bindings.py
```
