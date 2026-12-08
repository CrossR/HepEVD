// hits.hpp

#ifndef HEP_EVD_PY_HITS_HPP
#define HEP_EVD_PY_HITS_HPP

// Standard includes
#include <string>
#include <vector>

// Include nanobind headers
#include <nanobind/nanobind.h>
namespace nb = nanobind;

namespace HepEVD_py {

/**
 * Convert a 2D list/array of hits into HepEVD hits.
 *
 * Each row is (x, y, z, energy), with a PDG column after the energy for MC
 * hits, and then optionally (dimension, view) columns from the HitDimension
 * and HitType enums. So 4 or 6 columns for hits, and 5 or 7 for MC hits.
 *
 * Non-MC hits are also registered in the Python hit map, so properties can be
 * added to them later with set_hit_properties.
 *
 * @param hits The handle to the list/array of hits.
 * @param label The optional label for the hits (default: empty string).
 *
 * @throws std::runtime_error if the input has the wrong shape or values.
 */
template <typename T> std::vector<T> parse_hits(nb::handle hits, const std::string &label = "");

/**
 * Add the given list/array of hits to the server.
 *
 * @param hits The handle to the list/array of hits.
 * @param label The optional label for the hits (default: empty string).
 */
template <typename T> void add_hits(nb::handle hits, std::string label = "");

/**
 * Apply properties to the given hit.
 *
 * @param hit The handle to the hit. Only the first four values, (x, y, z, energy), are used to find it.
 * @param properties The dictionary of properties to be applied.
 */
void set_hit_properties(nb::handle hit, nb::dict properties);

} // namespace HepEVD_py

#endif // HEP_EVD_PY_HITS_HPP
