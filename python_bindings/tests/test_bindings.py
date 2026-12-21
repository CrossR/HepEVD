"""Tests for the HepEVD Python bindings.

Run with: HEP_EVD_NO_DISPLAY=1 pytest python_bindings/tests
pandas / polars / pyarrow / torch tests are skipped if they aren't installed.
"""

import json

import numpy as np
import pytest

import HepEVD


@pytest.fixture(autouse=True)
def server():
    """A fresh server, with a geometry, for every test."""
    HepEVD.reset_server(reset_geo=True)
    HepEVD.set_geometry("sbnd")
    yield
    HepEVD.reset_server(reset_geo=True)


def state():
    return json.loads(HepEVD._hepevd_impl._current_state())


def positions(hits):
    return [(h["position"]["x"], h["position"]["y"], h["position"]["z"], h["energy"]) for h in hits]


def properties(hit):
    return {name: (kind, value) for (name, kind), value in hit["properties"]}


# Hits from plain Python and numpy.


def test_hits_from_list_tuple_and_array():
    HepEVD.add_hits([[1, 2, 3, 4]])
    HepEVD.add_hits(((5, 6, 7, 8),))
    HepEVD.add_hits(np.array([[9, 10, 11, 12]], dtype=np.float32))
    assert positions(state()["hits"]) == [(1, 2, 3, 4), (5, 6, 7, 8), (9, 10, 11, 12)]


def test_hits_from_read_only_and_strided_arrays():
    read_only = np.arange(8.0).reshape(2, 4)
    read_only.flags.writeable = False
    HepEVD.add_hits(read_only)
    HepEVD.add_hits(np.asfortranarray(np.ones((1, 4))))
    assert len(state()["hits"]) == 3


def test_hits_with_only_xyz_get_zero_energy():
    HepEVD.add_hits([[1, 2, 3]])
    HepEVD.add_hits(np.ones((2, 3)))
    assert [h["energy"] for h in state()["hits"]] == [0, 0, 0]


def test_hits_with_dimension_and_view_columns():
    HepEVD.add_hits([[1, 0, 2, 3, HepEVD.HitDimension.TWO_D, HepEVD.HitType.TWO_D_V]])
    position = state()["hits"][0]["position"]
    assert (position["dim"], position["hitType"]) == ("2D", "V View")


def test_hits_wrong_shape_raises():
    with pytest.raises(RuntimeError, match="columns"):
        HepEVD.add_hits([[1, 2, 3, 4, 5]])


# Per-hit properties.


def test_property_dict_numeric_categoric_and_missing():
    HepEVD.add_hits(
        np.zeros((3, 4)),
        properties={"score": [0.5, float("nan"), 1.5], "kind": ["b", "a", "b"], "cluster": np.array([3, 4, 3])},
        categoric=["cluster"],
    )
    hits = state()["hits"]
    assert properties(hits[0]) == {
        "score": ("NUMERIC", 0.5),
        "kind": ("CATEGORIC", 1.0),
        "cluster": ("CATEGORIC", 3.0),
    }
    # The NaN score is skipped.
    assert "score" not in properties(hits[1])


def test_property_wrong_length_raises():
    with pytest.raises(RuntimeError, match="has 2 values"):
        HepEVD.add_hits(np.zeros((3, 4)), properties={"score": [1, 2]})


def test_property_names_need_a_table():
    with pytest.raises(TypeError):
        HepEVD.add_hits(np.zeros((3, 4)), properties=["score"])


def test_add_hit_properties_one_hit():
    hits = np.array([[1.0, 2, 3, 4]])
    HepEVD.add_hits(hits)
    HepEVD.add_hit_properties(hits[0], {"score": 2, "tag": 1}, categoric=["tag"])
    assert properties(state()["hits"][0]) == {"score": ("NUMERIC", 2.0), "tag": ("CATEGORIC", 1.0)}

    with pytest.raises(RuntimeError, match="No hit exists"):
        HepEVD.add_hit_properties([0, 0, 0, 0], {"score": 1})


# Tables with named columns.


def test_dict_of_columns():
    HepEVD.add_hits({"x": [1, 2], "y": [3, 4], "z": [5, 6], "e": [7, 8]})
    assert positions(state()["hits"]) == [(1, 3, 5, 7), (2, 4, 6, 8)]


def test_structured_array():
    hits = np.array([(1.0, 2.0, 3.0, 4.0)], dtype=[("x", "f8"), ("y", "f8"), ("z", "f8"), ("energy", "f4")])
    HepEVD.add_hits(hits)
    assert positions(state()["hits"]) == [(1, 2, 3, 4)]


def test_dataframe_columns_properties_and_views():
    pd = pytest.importorskip("pandas")
    df = pd.DataFrame(
        {
            "X": [1.0, 2.0],
            "y": [0.0, 0.0],
            "z": [3.0, 4.0],
            "charge": [5.0, 6.0],
            "view": ["U", "W"],
            "score": [0.1, None],
            "kind": pd.Categorical(["a", "b"]),
            "is_track": [True, False],
        }
    )
    HepEVD.add_hits(df, "df", properties=True, columns={"energy": "charge"})
    hits = state()["hits"]

    # A view, but no dim column: U / V / W hits are 2D.
    assert [(h["position"]["dim"], h["position"]["hitType"]) for h in hits] == [("2D", "U View"), ("2D", "W View")]
    assert [h["energy"] for h in hits] == [5, 6]
    assert [h["label"] for h in hits] == ["df", "df"]
    assert properties(hits[0]) == {
        "score": ("NUMERIC", 0.1),
        "kind": ("CATEGORIC", 0.0),
        "is_track": ("CATEGORIC", 1.0),
    }
    assert "score" not in properties(hits[1])


def test_dataframe_missing_column_raises():
    pd = pytest.importorskip("pandas")
    with pytest.raises(KeyError, match="No 'z' column"):
        HepEVD.add_hits(pd.DataFrame({"x": [1], "y": [2]}))


def test_dataframe_unknown_view_raises():
    pd = pytest.importorskip("pandas")
    with pytest.raises(ValueError, match="Unknown HitType"):
        HepEVD.add_hits(pd.DataFrame({"x": [1], "y": [2], "z": [3], "view": ["Q"]}))


def test_mc_hits_from_dataframe():
    pd = pytest.importorskip("pandas")
    HepEVD.add_mc(pd.DataFrame({"x": [1], "y": [2], "z": [3], "energy": [4], "pdg": [13]}))
    mc = state()["mcHits"][0]
    assert (properties(mc)["PDG"], mc["energy"]) == (("NUMERIC", 13.0), 4)

    with pytest.raises(KeyError, match="pdg"):
        HepEVD.add_mc(pd.DataFrame({"x": [1], "y": [2], "z": [3]}))


def test_polars_and_pyarrow():
    pl = pytest.importorskip("polars")
    pa = pytest.importorskip("pyarrow")
    HepEVD.add_hits(pl.DataFrame({"x": [1.0], "y": [2.0], "z": [3.0], "energy": [4.0]}))
    HepEVD.add_hits(pa.table({"x": [5.0], "y": [6.0], "z": [7.0], "energy": [8.0]}))
    assert positions(state()["hits"]) == [(1, 2, 3, 4), (5, 6, 7, 8)]


# torch.


def test_torch_tensors():
    torch = pytest.importorskip("torch")
    hits = torch.rand(5, 4, requires_grad=True)
    HepEVD.add_hits(hits, properties={"score": torch.arange(5)})
    HepEVD.add_hits(torch.rand(2, 3, dtype=torch.float16))
    HepEVD.add_image(torch.rand(4, 6))

    s = state()
    assert len(s["hits"]) == 7
    assert positions(s["hits"])[0] == pytest.approx(hits[0].tolist())
    assert properties(s["hits"][4]) == {"score": ("NUMERIC", 4.0)}
    assert (s["images"][0]["height"], s["images"][0]["width"]) == (4, 6)


# Particles.


def test_particles_legacy_formats():
    HepEVD.add_particles(np.ones((3, 10, 4)))
    HepEVD.add_particles([np.ones((2, 4)), [[1, 2, 3, 4]]], "list")
    particles = state()["particles"]
    assert [len(p["hits"]) for p in particles] == [10, 10, 10, 2, 1]
    assert particles[-1]["label"] == "list"


def test_particle_objects_with_metadata_and_hierarchy():
    parent = HepEVD.Particle(np.ones((5, 4)), "Muon")
    parent.primary = True
    parent.interaction_type = HepEVD.InteractionType.NEUTRINO
    parent.render_type = HepEVD.RenderType.TRACK
    parent.set_vertices([HepEVD.Point([1, 2, 3])])
    child = HepEVD.Particle([[1, 2, 3]], properties={"score": [1.0]})
    parent.add_child(child)

    assert (parent.n_hits, len(parent), parent.energy) == (5, 5, 5.0)
    assert child.parent_id == parent.id and parent.child_ids == [child.id]

    ids = HepEVD.add_particles([parent, child], "default")
    assert ids == [parent.id, child.id]

    p, c = state()["particles"]
    assert (p["label"], p["primary"], p["interactionType"], p["renderType"]) == ("Muon", True, "Neutrino", "Track")
    assert len(p["vertices"]) == 1
    assert p["childIDs"] == [c["id"]] and c["parentID"] == p["id"]
    # An unlabelled particle gets the add_particles label.
    assert c["label"] == "default"
    assert properties(c["hits"][0]) == {"score": ("NUMERIC", 1.0)}


def test_make_particles_from_ids():
    hits = np.arange(24.0).reshape(6, 4)
    particles = HepEVD.make_particles(hits, ids=[2, 1, 2, -1, 1, 1])
    assert list(particles) == [1, 2]
    assert [p.n_hits for p in particles.values()] == [3, 2]
    assert particles[1].label == "1"

    everything = HepEVD.make_particles(hits, ids=[2, 1, 2, -1, 1, 1], label="cluster", noise_id=None)
    assert list(everything) == [-1, 1, 2] and everything[-1].label == "cluster"


def test_add_particles_from_dataframe_ids():
    pd = pytest.importorskip("pandas")
    df = pd.DataFrame({"x": range(4), "y": 0.0, "z": 0.0, "cluster": [7, 7, 8, -1], "score": [1.0, 2, 3, 4]})
    ids = HepEVD.add_particles(df, ids="cluster", properties=True)
    particles = state()["particles"]
    assert len(ids) == 2
    assert [(p["label"], len(p["hits"])) for p in particles] == [("7", 2), ("8", 1)]
    # The ID column isn't a property.
    assert properties(particles[0]["hits"][1]) == {"score": ("NUMERIC", 2.0)}

    with pytest.raises(TypeError, match="ids="):
        HepEVD.add_particles(df)


# Markers, images, geometry and config.


def test_markers():
    point = HepEVD.Point([1, 2, 3], HepEVD.HitDimension.TWO_D, HepEVD.HitType.TWO_D_U)
    point.colour = "red"
    point.label = "vertex"
    line = HepEVD.Line([0, 0, 0], [1, 1, 1])
    ring = HepEVD.Ring([0, 0, 0], inner=1, outer=2)

    assert point.position == [1, 2, 3] and line.end == [1, 1, 1] and (ring.inner, ring.outer) == (1, 2)
    assert "Point" in repr(point)

    HepEVD.add_markers([point, line, ring, HepEVD.Line(HepEVD.Point([0, 0, 0]), HepEVD.Point([1, 0, 0]))])
    HepEVD.add_markers(HepEVD.Point([5, 5, 5]))
    markers = state()["markers"]
    assert len(markers) == 5
    assert (markers[0]["colour"], markers[0]["label"], markers[0]["position"]["hitType"]) == ("red", "vertex", "U View")


def test_images():
    HepEVD.add_image(np.arange(6).reshape(2, 3), "wires")
    image = state()["images"][0]
    assert (image["label"], image["width"], image["height"]) == ("wires", 3, 2)

    with pytest.raises(RuntimeError):
        HepEVD.add_image(np.ones((2, 2, 3)))


def test_light_from_rows_and_columns():
    # Two responses of one detector, and one of another.
    rows = [[0, 10, 20, 4, 5, 6, 1.5, 12.0], [0, 10, 20, 4, 5, 6, 3.0, 2.0], [50, 10, 20, 4, 5, 6, 1.5, 7.0]]
    HepEVD.add_light(rows)
    light = state()["light"]
    assert light["detectors"]["x"] == [0, 50]
    assert [light["detectors"][k] for k in ("xWidth", "yWidth", "zWidth")] == [[4, 4], [5, 5], [6, 6]]
    assert light["samples"] == {"detector": [0, 0, 1], "time": [1.5, 3.0, 1.5], "pe": [12.0, 2.0, 7.0]}

    # The same, as numpy and as columns, adds to the same detectors.
    HepEVD.add_light(np.array(rows[:1]))
    columns = {name: [value] for name, value in zip(["x", "y", "z", "dx", "dy", "dz", "t", "npe"], rows[2])}
    HepEVD.add_light(columns)
    light = state()["light"]
    assert len(light["detectors"]["x"]) == 2
    assert light["samples"]["detector"] == [0, 0, 1, 0, 1]

    # Named columns can be remapped.
    other = {name: [value] for name, value in zip(["x", "y", "z", "x_width", "y_width", "z_width", "t", "n"], rows[0])}
    HepEVD.add_light(other, columns={"pe": "n"})
    assert len(state()["light"]["samples"]["pe"]) == 6

    with pytest.raises(KeyError, match="'pe'"):
        HepEVD.add_light({k: [1] for k in ["x", "y", "z", "dx", "dy", "dz", "t"]})


def test_light_detectors_without_responses():
    HepEVD.add_light_detectors([[1, 2, 3, 4, 5, 6], [7, 8, 9, 4, 5, 6]])
    HepEVD.add_light([[1, 2, 3, 4, 5, 6, 2.0, 3.0]])
    light = state()["light"]
    assert light["detectors"]["x"] == [1, 7]
    assert light["samples"]["detector"] == [0]

    with pytest.raises(RuntimeError, match="6 columns"):
        HepEVD.add_light_detectors([[1, 2, 3]])
    with pytest.raises(RuntimeError, match="8 columns"):
        HepEVD.add_light([[1, 2, 3, 4, 5, 6]])


def test_light_skips_responses_it_cannot_draw():
    HepEVD.add_light([[0, 0, 0, 1, 1, 1, float("nan"), 1.0], [0, 0, 0, 1, 1, 1, 1.0, 1.0]])
    assert state()["light"]["samples"]["time"] == [1.0]
    HepEVD.clear_state()
    assert "light" not in state()


def test_light_from_dataframe():
    pd = pytest.importorskip("pandas")
    df = pd.DataFrame(
        {"X": [0, 0], "Y": [1, 1], "Z": [2, 2], "dx": [3, 3], "dy": [3, 3], "dz": [3, 3], "time": [5, 9], "PE": [1.0, 4.0]}
    )
    HepEVD.add_light(df)
    assert state()["light"]["samples"]["pe"] == [1.0, 4.0]


def test_graph_nodes_and_edges():
    HepEVD.add_graph([[0, 1, 2], [3, 4, 5], [6, 7, 8]], [[0, 1], [1, 2]], "similarity")
    (graph,) = state()["graphs"]
    assert graph["label"] == "similarity"
    assert graph["nodes"]["count"] == 3 and graph["nodes"]["x"] == [0, 3, 6]
    assert (graph["edges"]["count"], graph["edges"]["source"], graph["edges"]["target"]) == (2, [0, 1], [1, 2])
    assert "colour" not in graph["nodes"] and "id" not in graph["nodes"] and "colour" not in graph["edges"]


def test_graph_colours_and_ids():
    nodes = np.array([[0, 0, 0], [1, 1, 1], [2, 2, 2]])
    edges = np.array([[0, 1], [1, 2], [0, 2]])
    HepEVD.add_graph(nodes, edges, node_colours="red", edge_colours=["blue", "blue", "#ff8800"], ids=[10, 11, 12])
    graph = state()["graphs"][0]
    assert graph["nodes"]["colour"] == {"names": ["red"], "index": 0}
    names, index = graph["edges"]["colour"]["names"], graph["edges"]["colour"]["index"]
    assert [names[i] for i in index] == ["blue", "blue", "#ff8800"]
    assert graph["nodes"]["id"] == ["10", "11", "12"]

    # A list of colours, a tuple of edges and numpy strings all work.
    HepEVD.add_graph(nodes.tolist(), ((0, 1),), node_colours=np.array(["a", "b", "c"]))
    assert len(state()["graphs"]) == 2


def test_graph_2d_nodes():
    U, TWO_D = HepEVD.HitType.TWO_D_U, HepEVD.HitDimension.TWO_D
    HepEVD.add_graph([[1, 0, 5, int(TWO_D), int(U)], [2, 0, 6, int(TWO_D), int(U)]], [[0, 1]])
    nodes = state()["graphs"][0]["nodes"]
    # 2D nodes are drawn in XY, as 2D hits are.
    assert (nodes["x"], nodes["y"], nodes["z"]) == ([1, 2], [5, 6], [0, 0])
    assert nodes["dim"] == {"names": ["2D"], "index": 0} and nodes["hitType"]["names"] == ["U View"]


def test_graph_without_edges_or_nodes():
    HepEVD.add_graph([[0, 0, 0]], [])
    assert state()["graphs"][0]["edges"]["count"] == 0
    HepEVD.add_graph([], [])
    assert len(state()["graphs"]) == 2
    HepEVD.clear_state()
    assert "graphs" not in state()


def test_graph_errors():
    nodes = [[0, 0, 0], [1, 1, 1]]

    with pytest.raises(RuntimeError, match="source"):
        HepEVD.add_graph(nodes, [[2, 0]])
    with pytest.raises(RuntimeError, match="target"):
        HepEVD.add_graph(nodes, [[0, 2]])
    with pytest.raises(RuntimeError, match="target"):
        HepEVD.add_graph(nodes, [[0, -1]])
    with pytest.raises(RuntimeError, match="source"):
        HepEVD.add_graph(nodes, [[0.5, 1]])
    with pytest.raises(RuntimeError, match="2 columns"):
        HepEVD.add_graph(nodes, [[0, 1, 1]])
    with pytest.raises(RuntimeError, match="3 columns"):
        HepEVD.add_graph([[0, 0]], [])
    with pytest.raises(RuntimeError, match="need nodes"):
        HepEVD.add_graph([], [[0, 1]])
    with pytest.raises(RuntimeError, match="dimension"):
        HepEVD.add_graph([[0, 0, 0, 5, 0]], [])
    with pytest.raises(ValueError, match="3 node colours for 2"):
        HepEVD.add_graph(nodes, [[0, 1]], node_colours=["a", "b", "c"])
    with pytest.raises(ValueError, match="node IDs"):
        HepEVD.add_graph(nodes, [[0, 1]], ids=["only one"])
    assert "graphs" not in state()


def test_large_graph():
    rng = np.random.default_rng(1)
    nodes = rng.random((20000, 3)) * 100
    edges = rng.integers(0, 20000, size=(60000, 2))
    HepEVD.add_graph(nodes, edges, node_colours="green")
    graph = state()["graphs"][0]
    assert (graph["nodes"]["count"], graph["edges"]["count"]) == (20000, 60000)


def test_geometry():
    assert "sbnd" in HepEVD.list_detectors()

    HepEVD.reset_server(reset_geo=True)
    with pytest.raises(RuntimeError, match="Known detectors are"):
        HepEVD.set_geometry("not_a_detector")

    HepEVD.set_geometry(
        [
            HepEVD.BoxVolume([0, 0, 0], 1, 2, 3),
            HepEVD.TrapezoidVolume([0, 0, 0], [0, 1, 0], [1, 1, 0], [0, 0, 0], [1, 0, 0]),
            HepEVD.Rectangle2DVolume([0, 0, 0], [0, 1, 0], [1, 1, 0], [0, 0, 0], [1, 0, 0]),
        ]
    )
    assert HepEVD.is_initialised(quiet=True)

    HepEVD.reset_server(reset_geo=True)
    HepEVD.set_geometry(np.array([[0, 0, 0, 1, 1, 1]]))
    assert HepEVD.is_initialised(quiet=True)


def test_config():
    HepEVD.set_config({"show2D": False}, hitSize=2, hitColour="white")
    with pytest.raises(RuntimeError, match="Unknown config key"):
        HepEVD.set_config(notAnOption=1)


def test_states():
    HepEVD.add_hits([[1, 2, 3, 4]])
    HepEVD.set_mc_string("\\nu_e")
    HepEVD.clear_state()
    assert state()["hits"] == []

    HepEVD.add_hits([[1, 2, 3, 4]])
    HepEVD.save_state("First")
    assert state()["hits"] == []


def test_version():
    assert HepEVD.__version__.count(".") == 2
