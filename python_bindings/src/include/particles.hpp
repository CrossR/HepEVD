// particles.hpp

#ifndef HEP_EVD_PY_PARTICLES_HPP
#define HEP_EVD_PY_PARTICLES_HPP

// Standard includes
#include <string>
#include <vector>

// Include nanobind headers
#include <nanobind/nanobind.h>
namespace nb = nanobind;

namespace HepEVD_py {

/**
 * Bind the Particle class, and the InteractionType / RenderType enums.
 *
 * @param m The module to add them to.
 */
void init_particle_classes(nb::module_ &m);

/**
 * Add the given particles to the server.
 *
 * Each particle is either a Particle object, or a 2D list/array of hits (in
 * the add_hits format). So a 3D (P, H, Y) array works too.
 *
 * @param particles The handle to the list/array of particles.
 * @param label The optional label for the particles (default: empty string).
 *              Particle objects keep their own label, unless it is empty.
 *
 * @return The IDs of the added particles.
 */
std::vector<std::string> add_particles(nb::handle particles, std::string label = "");

} // namespace HepEVD_py

#endif // HEP_EVD_PY_PARTICLES_HPP
