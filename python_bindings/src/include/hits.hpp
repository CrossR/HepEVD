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

// One named property, with a value for every hit being added.
struct PropertyColumn {
    std::string name;
    bool categoric = false;
    std::vector<double> values;
};
using PropertyColumns = std::vector<PropertyColumn>;

/**
 * Read a dictionary of per-hit properties: {name: 1D list/array of values}.
 *
 * @param properties The dictionary, or None for no properties.
 * @param categoric The names of the properties that are categoric (others are numeric), or None.
 * @param numHits The number of hits each property must have a value for.
 *
 * @throws std::runtime_error if a property has the wrong number of values.
 */
PropertyColumns parse_properties(nb::handle properties, nb::handle categoric, size_t numHits);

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
template <typename T>
std::vector<T> parse_hits(nb::handle hits, const std::string &label = "", nb::handle properties = nb::none(),
                          nb::handle categoric = nb::none());

/**
 * Add the given list/array of hits to the server.
 *
 * @param hits The handle to the list/array of hits.
 * @param label The optional label for the hits (default: empty string).
 * @param properties Optional {name: values} dictionary of per-hit properties. NaN values are skipped.
 * @param categoric Optional names of the properties that are categoric, rather than numeric.
 */
template <typename T>
void add_hits(nb::handle hits, std::string label = "", nb::handle properties = nb::none(),
              nb::handle categoric = nb::none());

/**
 * Apply properties to the given hit.
 *
 * @param hit The handle to the hit. Only the first four values, (x, y, z, energy), are used to find it.
 * @param properties The dictionary of properties to be applied.
 * @param categoric Optional names of the properties that are categoric, rather than numeric.
 */
void set_hit_properties(nb::handle hit, nb::dict properties, nb::handle categoric = nb::none());

} // namespace HepEVD_py

#endif // HEP_EVD_PY_HITS_HPP
