// light.hpp

#ifndef HEP_EVD_PY_LIGHT_HPP
#define HEP_EVD_PY_LIGHT_HPP

// Include nanobind headers
#include <nanobind/nanobind.h>
namespace nb = nanobind;

namespace HepEVD_py {

/**
 * Add light detectors, with no responses, to the current state, so they are
 * drawn even if they never saw any light.
 *
 * @param detectors A 2D table of (x, y, z, x_width, y_width, z_width) rows.
 */
void add_light_detectors(nb::handle detectors);

/**
 * Add light detector responses to the current state. Each row is one response
 * of one detector, and detectors with the same box are the same detector.
 *
 * @param responses A 2D table of (x, y, z, x_width, y_width, z_width, time, pe) rows.
 */
void add_light(nb::handle responses, const std::string &timeUnit);

} // namespace HepEVD_py

#endif // HEP_EVD_PY_LIGHT_HPP
