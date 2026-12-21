//
// HepEVD Python Bindings
//

#ifndef HEP_EVD_PYTHON_H
#define HEP_EVD_PYTHON_H

#include <nanobind/nanobind.h>
#include <nanobind/ndarray.h>
#include <nanobind/stl/string.h>
#include <nanobind/stl/vector.h>

// Include the HepEVD header files.
#define HEP_EVD_BASE_HELPER 1
#include "hep_evd.h"

// And any local includes...
#include "include/geometry.hpp"
#include "include/global.hpp"
#include "include/graph.hpp"
#include "include/hits.hpp"
#include "include/images.hpp"
#include "include/light.hpp"
#include "include/markers.hpp"
#include "include/particles.hpp"

namespace nb = nanobind;

/**
 * Loads the HepEVD configuration from a provided Python dictionary.
 *
 * Values can be any type: they are converted with str(), so True / 1 / "1"
 * are all fine for the boolean options.
 *
 * @param config A Python dictionary containing the configuration settings.
 *
 * @throws std::runtime_error If the provided config is not a dictionary.
 */
void load_config(nb::object config) {

    if (!nb::isinstance<nb::dict>(config))
        throw std::runtime_error("HepEVD: Config must be a dictionary");

    if (HepEVD::hepEVDServer == nullptr)
        throw std::runtime_error("HepEVD: Set the geometry (set_geometry) before setting the config");

    nb::dict config_dict = nb::cast<nb::dict>(config);

    for (auto keyValueHandle : config_dict.items()) {
        std::string key = nb::cast<std::string>(keyValueHandle[0]);
        // Use str(), so that e.g. True / 1 / 2.5 are all fine.
        nb::handle valueHandle = keyValueHandle[1];
        PyObject *valueStr = PyObject_Str(valueHandle.ptr());
        if (valueStr == nullptr)
            throw nb::python_error();
        std::string value = nb::cast<std::string>(nb::steal<nb::str>(valueStr));
        HepEVD::hepEVDServer->getConfig()->set(key, value);
    }
}

/**
 * Set what the current interaction string is.
 *
 * @param mc_string A Python string containing the MC interaction string.
 */
void set_mc_string(nb::object mc_string) {

    if (!nb::isinstance<nb::str>(mc_string))
        throw std::runtime_error("HepEVD: MC string must be a string");

    if (HepEVD::hepEVDServer == nullptr)
        throw std::runtime_error("HepEVD: Set the geometry (set_geometry) before setting the MC string");

    HepEVD::hepEVDServer->setMCTruth(nb::cast<std::string>(mc_string));
}

/**
 * The current state as a JSON string (using the slower, but complete, nlohmann
 * output). For tests and debugging: not part of the public API.
 */
std::string current_state_json() {
    if (!HepEVD::isServerInitialised(true))
        throw std::runtime_error("HepEVD: Set the geometry (set_geometry) first");

    const HepEVD::EventState *state = HepEVD::hepEVDServer->getState();
    json j;
    j["name"] = state->m_name;
    j["mcTruth"] = HepEVD::hepEVDServer->getMCTruth();
    j["hits"] = state->m_hits;
    j["mcHits"] = state->m_mcHits;
    j["particles"] = state->m_particles;
    j["markers"] = state->m_markers;
    j["images"] = state->m_images;
    if (!state->m_light.empty())
        j["light"] = state->m_light;
    if (!state->m_graphs.empty())
        j["graphs"] = state->m_graphs;
    return j.dump();
}

// The typing used for 2D tables of hits in the stubs.
#define HEP_EVD_TABLE "collections.abc.Sequence[collections.abc.Sequence[float]]"
#define HEP_EVD_PROPS "dict[str, collections.abc.Sequence[float]] | None"

// This is the compiled core. Most users should use the HepEVD package, which
// wraps the functions here to also accept DataFrames, tensors etc. and has
// the full documentation.
NB_MODULE(_hepevd_impl, m) {

    m.doc() = "HepEVD - High Energy Physics Event Display (compiled core: use the HepEVD package instead)";
    m.attr("__version__") = HEP_EVD_VERSION;

    // Enums first, so they can be used as default arguments below.
    nb::enum_<HepEVD::HitType>(m, "HitType",
                               "Enum for various possible hit types. This is mostly useful for LArTPC view data.",
                               nb::is_arithmetic())
        .value("GENERAL", HepEVD::HitType::GENERAL, "General hit type")
        .value("TWO_D_U", HepEVD::HitType::TWO_D_U, "A 2D U View hit, from a LArTPC")
        .value("TWO_D_V", HepEVD::HitType::TWO_D_V, "A 2D V View hit, from a LArTPC")
        .value("TWO_D_W", HepEVD::HitType::TWO_D_W, "A 2D W View hit, from a LArTPC");

    nb::enum_<HepEVD::HitDimension>(m, "HitDimension", "Enum to distinguish between 3D and 2D hits.",
                                    nb::is_arithmetic())
        .value("TWO_D", HepEVD::HitDimension::TWO_D, "A 2D hit")
        .value("THREE_D", HepEVD::HitDimension::THREE_D, "A 3D hit");

    // Server / state management. These need no wrapping, so are documented here.
    m.def("is_initialised", &HepEVD::isServerInitialised,
          "Is the server initialised, i.e. has the geometry been set?\n\n"
          "Args:\n"
          "    quiet: If False, log a message explaining what to do when it isn't.",
          nb::arg("quiet") = false);
    m.def("start_server", &HepEVD_py::start_server,
          "Start the web server, and block until it is stopped (with the Quit button, or Ctrl+C).\n\n"
          "The address to open is printed. Set the HEP_EVD_PORT / HEP_EVD_HOST environment variables "
          "to change it, or HEP_EVD_NO_DISPLAY=1 to skip showing anything (e.g. in tests).\n\n"
          "Args:\n"
          "    start_state: The index of the state to show first. By default, the last saved state.\n"
          "    clear_on_show: Clear all states once the server stops, ready for the next event.",
          nb::arg("start_state") = -1, nb::arg("clear_on_show") = true);
    m.def("set_verbose", &HepEVD::setVerboseLogging, "Turn verbose logging of what HepEVD is doing on or off.",
          nb::arg("verbose"));

    m.def("save_state", &HepEVD::saveState,
          "Save everything added so far as a named state, and start a new, empty one.\n\n"
          "States can be switched between in the UI: e.g. one per reconstruction step.\n\n"
          "Args:\n"
          "    state_name: The name shown for this state in the UI.\n"
          "    min_size: If not -1, start the server once there are at least this many states.\n"
          "    clear_on_show: With min_size, clear the states once that server stops.",
          nb::arg("state_name"), nb::arg("min_size") = -1, nb::arg("clear_on_show") = true);
    m.def("reset_server", &HepEVD::resetServer,
          "Remove every state (e.g. to move to the next event).\n\n"
          "Args:\n"
          "    reset_geo: Also remove the geometry, so set_geometry must be called again.",
          nb::arg("reset_geo") = false);
    m.def("clear_state", &HepEVD::clearState,
          "Remove everything from the current state only.\n\n"
          "Args:\n"
          "    full_reset: Also clear the MC truth string.",
          nb::arg("full_reset") = false);

    m.def("set_mc_string", &set_mc_string,
          "Set the MC truth string shown in the UI (e.g. the interaction). LaTeX, like '\\\\nu_e', is rendered.",
          nb::arg("mc_string"));
    m.def("set_config", &load_config, "Set top-level UI options. See HepEVD.set_config.", nb::arg("config"),
          nb::sig("def set_config(config: dict[str, object]) -> None"));

    // Geometry
    HepEVD_py::init_geometry_classes(m);
    m.def("set_geometry", &HepEVD_py::set_geometry, "Set the detector geometry. See HepEVD.set_geometry.",
          nb::arg("geometry"),
          nb::sig("def set_geometry(geometry: str | " HEP_EVD_TABLE
                  " | collections.abc.Sequence[BoxVolume | TrapezoidVolume | Rectangle2DVolume]) -> None"));
    m.def("list_detectors", &HepEVD_py::list_detectors,
          "The names of the predefined detector geometries, for set_geometry.");

    // Hits
    m.def("add_hits", &HepEVD_py::add_hits<HepEVD::Hit>, "Add hits. See HepEVD.add_hits.", nb::arg("hits"),
          nb::arg("label") = "", nb::arg("properties") = nb::none(), nb::arg("categoric") = nb::none(),
          nb::sig("def add_hits(hits: " HEP_EVD_TABLE ", label: str = '', properties: " HEP_EVD_PROPS
                  " = None, categoric: collections.abc.Sequence[str] | None = None) -> None"));
    m.def("add_mc", &HepEVD_py::add_hits<HepEVD::MCHit>, "Add MC hits. See HepEVD.add_mc.", nb::arg("mcHits"),
          nb::arg("label") = "", nb::arg("properties") = nb::none(), nb::arg("categoric") = nb::none(),
          nb::sig("def add_mc(mcHits: " HEP_EVD_TABLE ", label: str = '', properties: " HEP_EVD_PROPS
                  " = None, categoric: collections.abc.Sequence[str] | None = None) -> None"));
    m.def("add_hit_properties", &HepEVD_py::set_hit_properties,
          "Add properties to one hit. See HepEVD.add_hit_properties.", nb::arg("hit"), nb::arg("properties"),
          nb::arg("categoric") = nb::none(),
          nb::sig("def add_hit_properties(hit: collections.abc.Sequence[float], properties: dict[str, float], "
                  "categoric: collections.abc.Sequence[str] | None = None) -> None"));

    // Particles
    HepEVD_py::init_particle_classes(m);
    m.def("add_particles", &HepEVD_py::add_particles, "Add particles. See HepEVD.add_particles.", nb::arg("particles"),
          nb::arg("label") = "",
          nb::sig("def add_particles(particles: collections.abc.Sequence[Particle | " HEP_EVD_TABLE
                  "], label: str = '') -> list[str]"));

    // Markers
    HepEVD_py::init_marker_classes(m);
    m.def("add_markers", &HepEVD_py::add_markers,
          "Add markers (Point, Line or Ring objects) to the current state.\n\n"
          "Set any colours, labels, dimensions etc. on the markers before adding them.",
          nb::arg("markers"), nb::sig("def add_markers(markers: collections.abc.Sequence[Marker]) -> None"));

    // Testing / debugging only.
    m.def("_current_state", &current_state_json, "The current state as a JSON string. For tests / debugging.");

    // Graphs
    m.def("add_graph", &HepEVD_py::add_graph, "Add a graph. See HepEVD.add_graph.", nb::arg("nodes"), nb::arg("edges"),
          nb::arg("node_colours"), nb::arg("edge_colours"), nb::arg("ids"), nb::arg("label"),
          nb::sig("def add_graph(nodes: " HEP_EVD_TABLE ", edges: " HEP_EVD_TABLE
                  ", node_colours: collections.abc.Sequence[str], edge_colours: collections.abc.Sequence[str], "
                  "ids: collections.abc.Sequence[str], label: str) -> None"));

    // Light detectors
    m.def("add_light_detectors", &HepEVD_py::add_light_detectors,
          "Add light detectors. See HepEVD.add_light_detectors.", nb::arg("detectors"),
          nb::sig("def add_light_detectors(detectors: " HEP_EVD_TABLE ") -> None"));
    m.def("add_light", &HepEVD_py::add_light, "Add light detector responses. See HepEVD.add_light.",
          nb::arg("responses"), nb::arg("time_unit") = "us",
          nb::sig("def add_light(responses: " HEP_EVD_TABLE ", time_unit: str = 'us') -> None"));

    // Images
    m.def("add_image", &HepEVD_py::add_image, "Add a 2D image. See HepEVD.add_image.", nb::arg("image"),
          nb::arg("label") = "", nb::sig("def add_image(image: " HEP_EVD_TABLE ", label: str = '') -> None"));
}

#endif // HEP_EVD_PYTHON_H
