// geometry.hpp

#ifndef HEP_EVD_PY_GEOMETRY_HPP
#define HEP_EVD_PY_GEOMETRY_HPP

// Standard includes
#include <string>
#include <vector>

#include <nanobind/nanobind.h>
namespace nb = nanobind;

namespace HepEVD_py {

/**
 * Bind the geometry volume classes (BoxVolume, TrapezoidVolume, Rectangle2DVolume).
 *
 * @param m The module to add them to.
 */
void init_geometry_classes(nb::module_ &m);

/**
 * Set the detector geometry, creating the server.
 *
 * @param geometry Either the name of a known detector, a (N, 6) list/array of
 *                 boxes (x, y, z, x_width, y_width, z_width), or a list of
 *                 volume objects.
 */
void set_geometry(nb::object geometry);

/**
 * The names of the predefined detector geometries.
 */
std::vector<std::string> list_detectors();

} // namespace HepEVD_py

#endif // HEP_EVD_PY_GEOMETRY_HPP
