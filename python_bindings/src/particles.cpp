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

namespace nb = nanobind;

namespace HepEVD_py {

void add_particles(nb::handle particles, std::string label) {

    if (!HepEVD::isServerInitialised())
        return;

    if (!isArrayOrList(particles))
        throw std::runtime_error("HepEVD: Particles must be an array or list");

    BasicSizeInfo arraySize = getBasicSizeInfo(particles);

    // An empty list of particles is fine, there is just nothing to add.
    if (arraySize.size() == 1 && arraySize[0] == 0)
        return;

    // For now, we only a flat list of particles.
    // That is:
    // - A 3D array: (P, H, Y) where P is the number of particles and H is the number of hits per particle.
    //   Y is the same as for hits: (x, y, z, energy), optionally followed by (dimension, view).
    // TODO: Ideally, we want to support any number of levels of nesting, such
    // that we can have complex parent-child relationships.
    // For now, we will just assume a flat list of particles.
    if (arraySize.size() != 3)
        throw std::runtime_error(
            "HepEVD: Particles array must be 3D!\n "
            "Expected shape (P, H, Y) where P is the number of particles and H is the number of hits per particle.\n");

    HepEVD::Particles hepEVDParticles;
    const int numParticles = arraySize[0];

    for (int particleIdx = 0; particleIdx < numParticles; particleIdx++) {

        // Each particle is a 2D list/array of hits, in the same format as add_hits.
        // That also registers the hits, so properties can be added to them later.
        nb::object particleObj = particles[particleIdx];
        HepEVD::Hits particleHits = parse_hits<HepEVD::Hit>(particleObj, label);

        // Now, we can create a HepEVD particle object.
        std::string id(HepEVD::getUUID());
        HepEVD::Particle hepParticle(particleHits, id, label);
        hepEVDParticles.push_back(hepParticle);
    }

    // Finally, we can add the particles to the HepEVD server.
    HepEVD::hepEVDLog("Adding " + std::to_string(hepEVDParticles.size()) + " particles to the HepEVD server.");
    HepEVD::getServer()->addParticles(hepEVDParticles);
}

} // namespace HepEVD_py
