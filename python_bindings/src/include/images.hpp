// images.hpp

#ifndef HEP_EVD_PY_IMAGES_HPP
#define HEP_EVD_PY_IMAGES_HPP

// Standard includes
#include <string>

// Include nanobind headers
#include <nanobind/nanobind.h>
namespace nb = nanobind;

namespace HepEVD_py {

/**
 * Add a 2D monochrome image (e.g. a wire vs time plot) to the current state.
 *
 * @param image The 2D list/array of pixel values, (rows, columns).
 * @param label The label shown for the image in the UI.
 */
void add_image(nb::handle image, const std::string &label = "");

} // namespace HepEVD_py

#endif // HEP_EVD_PY_IMAGES_HPP
