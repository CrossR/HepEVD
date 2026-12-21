"""HepEVD: a web-based event display for particle physics data.

Set a geometry, add hits / particles / markers / images, then start the server
and open the printed address in a browser:

    >>> import HepEVD
    >>> HepEVD.set_geometry("dunefd_1x2x6")
    >>> HepEVD.add_hits(hits)  # list, numpy array, torch tensor, DataFrame...
    >>> HepEVD.start_server()

Use save_state between steps to view each step separately in the UI.
"""

import os as _os
import pathlib as _pathlib

from . import _hepevd_impl
from ._api import (
    Particle,
    add_hit_properties,
    add_hits,
    add_image,
    add_graph,
    add_light,
    add_light_detectors,
    add_markers,
    add_mc,
    add_particles,
    make_particles,
    set_config,
    set_geometry,
)
from ._hepevd_impl import (
    BoxVolume,
    HitDimension,
    HitType,
    InteractionType,
    Line,
    Marker,
    Point,
    Position,
    Rectangle2DVolume,
    RenderType,
    Ring,
    TrapezoidVolume,
    __version__,
    clear_state,
    is_initialised,
    list_detectors,
    reset_server,
    save_state,
    set_mc_string,
    set_verbose,
    start_server,
)

__all__ = [
    # Setup
    "set_geometry",
    "list_detectors",
    "set_config",
    "set_verbose",
    "is_initialised",
    # Data
    "add_hits",
    "add_mc",
    "add_hit_properties",
    "add_particles",
    "make_particles",
    "add_markers",
    "add_image",
    "add_graph",
    "add_light",
    "add_light_detectors",
    "set_mc_string",
    # States and the server
    "save_state",
    "clear_state",
    "reset_server",
    "start_server",
    # Classes and enums
    "Particle",
    "Marker",
    "Point",
    "Line",
    "Ring",
    "Position",
    "BoxVolume",
    "TrapezoidVolume",
    "Rectangle2DVolume",
    "HitType",
    "HitDimension",
    "InteractionType",
    "RenderType",
]

# The server serves the web UI from the copy installed alongside this package.
if not _os.environ.get("HEP_EVD_WEB_FOLDER"):
    _os.environ["HEP_EVD_WEB_FOLDER"] = str((_pathlib.Path(__file__).parent / "web").resolve())
