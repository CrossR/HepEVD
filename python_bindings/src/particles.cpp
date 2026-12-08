//
// Particle-based functions for the HepEVD Python Bindings
//

// Standard includes
#include <stdexcept>
#include <string>
#include <vector>

// Include the HepEVD header files.
#define HEP_EVD_BASE_HELPER 1
#include "hep_evd.h"

// Local Includes
#include "include/array_list_utils.hpp"
#include "include/global.hpp"
#include "include/hits.hpp"
#include "include/particles.hpp"

// Include nanobind
#include <nanobind/nanobind.h>
#include <nanobind/ndarray.h>
#include <nanobind/stl/string.h>
#include <nanobind/stl/vector.h>

namespace nb = nanobind;
using namespace nb::literals;

namespace HepEVD_py {

void init_particle_classes(nb::module_ &m) {

    nb::enum_<HepEVD::InteractionType>(m, "InteractionType",
                                       "Where a particle came from. The UI can filter particles by this.")
        .value("BEAM", HepEVD::BEAM, "From the beam, e.g. a test beam particle")
        .value("COSMIC", HepEVD::COSMIC, "A cosmic ray")
        .value("NEUTRINO", HepEVD::NEUTRINO, "From a neutrino interaction")
        .value("OTHER", HepEVD::OTHER, "Anything else (the default)");

    nb::enum_<HepEVD::RenderType>(m, "RenderType", "How the UI should draw a particle.")
        .value("PARTICLE", HepEVD::PARTICLE, "Draw the hits (the default)")
        .value("TRACK", HepEVD::TRACK, "Draw as a track: a line through the hits")
        .value("SHOWER", HepEVD::SHOWER, "Draw as a shower");

    nb::class_<HepEVD::Particle>(
        m, "Particle",
        "A particle: a group of hits, plus metadata (label, hierarchy, interaction type...).\n\n"
        "This is the low-level class: use HepEVD.Particle, which also accepts DataFrames, tensors etc.")
        .def(
            "__init__",
            [](HepEVD::Particle *self, nb::handle hits, const std::string &label, nb::handle properties,
               nb::handle categoric) {
                new (self) HepEVD::Particle(parse_hits<HepEVD::Hit>(hits, label, properties, categoric), "", label);
            },
            "hits"_a, "label"_a = "", "properties"_a = nb::none(), "categoric"_a = nb::none(),
            nb::sig("def __init__(self, hits: collections.abc.Sequence[collections.abc.Sequence[float]], "
                    "label: str = '', properties: dict[str, collections.abc.Sequence[float]] | None = None, "
                    "categoric: collections.abc.Sequence[str] | None = None) -> None"))
        .def_prop_ro("id", &HepEVD::Particle::getID, "The unique ID of this particle.")
        .def_prop_rw("label", &HepEVD::Particle::getLabel, &HepEVD::Particle::setLabel,
                     "The label shown for this particle in the UI.")
        .def_prop_ro("n_hits", &HepEVD::Particle::getNHits, "The number of hits in this particle.")
        .def_prop_ro("energy", &HepEVD::Particle::getEnergy, "The total energy of this particle's hits.")
        .def_prop_rw("primary", &HepEVD::Particle::getPrimary, &HepEVD::Particle::setPrimary,
                     "Is this a primary particle (i.e. the top of a hierarchy)?")
        .def_prop_rw("interaction_type", &HepEVD::Particle::getInteractionType, &HepEVD::Particle::setInteractionType,
                     "Where this particle came from (an InteractionType).")
        .def_prop_rw("render_type", &HepEVD::Particle::getRenderType, &HepEVD::Particle::setRenderType,
                     "How this particle is drawn (a RenderType).")
        .def_prop_rw("parent_id", &HepEVD::Particle::getParentID, &HepEVD::Particle::setParentID,
                     "The ID of this particle's parent, or '' for none. Prefer add_child, which sets both sides.")
        .def_prop_ro("child_ids", &HepEVD::Particle::getChildIDs, "The IDs of this particle's children.")
        .def(
            "add_child",
            [](HepEVD::Particle &self, HepEVD::Particle &child) {
                self.addChild(child.getID());
                child.setParentID(self.getID());
            },
            "child"_a, "Make `child` a child of this particle (setting its parent ID to this particle).")
        .def(
            "set_vertices",
            [](HepEVD::Particle &self, const std::vector<HepEVD::Point> &vertices) {
                self.setVertices(HepEVD::Markers(vertices.begin(), vertices.end()));
            },
            "vertices"_a, "Set the vertices of this particle, as a list of Point markers.")
        .def("__len__", &HepEVD::Particle::getNHits)
        .def("__repr__", [](const HepEVD::Particle &self) {
            std::string repr = "Particle(id='" + self.getID() + "', n_hits=" + std::to_string(self.getNHits());
            if (!self.getLabel().empty())
                repr += ", label='" + self.getLabel() + "'";
            return repr + ")";
        });
}

std::vector<std::string> add_particles(nb::handle particles, std::string label) {

    std::vector<std::string> ids;

    if (!HepEVD::isServerInitialised())
        return ids;

    if (!isArrayOrList(particles))
        throw std::runtime_error("HepEVD: Particles must be an array or list");

    BasicSizeInfo arraySize = getBasicSizeInfo(particles);

    // An empty list of particles is fine, there is just nothing to add.
    if (arraySize.size() == 1 && arraySize[0] == 0)
        return ids;

    HepEVD::Particles hepEVDParticles;
    const int numParticles = arraySize[0];

    for (int particleIdx = 0; particleIdx < numParticles; particleIdx++) {

        nb::object particleObj = particles[particleIdx];

        // Either an already-built Particle...
        if (nb::isinstance<HepEVD::Particle>(particleObj)) {
            HepEVD::Particle particle = nb::cast<HepEVD::Particle>(particleObj);

            if (particle.getLabel().empty() && !label.empty())
                particle.setLabel(label);

            hepEVDParticles.push_back(particle);
            continue;
        }

        // ...or a 2D list/array of hits, in the same format as add_hits.
        // That also registers the hits, so properties can be added to them later.
        if (!isArrayOrList(particleObj) || getBasicSizeInfo(particleObj).size() != 2)
            throw std::runtime_error("HepEVD: Each particle must be a Particle, or a 2D list/array of hits, "
                                     "but particle " +
                                     std::to_string(particleIdx) + " is not");

        HepEVD::Hits particleHits = parse_hits<HepEVD::Hit>(particleObj, label);
        hepEVDParticles.push_back(HepEVD::Particle(particleHits, HepEVD::getUUID(), label));
    }

    for (const auto &particle : hepEVDParticles)
        ids.push_back(particle.getID());

    // Finally, we can add the particles to the HepEVD server.
    HepEVD::hepEVDLog("Adding " + std::to_string(hepEVDParticles.size()) + " particles to the HepEVD server.");
    HepEVD::getServer()->addParticles(hepEVDParticles);

    return ids;
}

} // namespace HepEVD_py
