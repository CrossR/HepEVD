//
// Image functions for the HepEVD Python Bindings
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
#include "include/images.hpp"

// Include nanobind
#include <nanobind/nanobind.h>
#include <nanobind/stl/string.h>

namespace nb = nanobind;

namespace HepEVD_py {

void add_image(nb::handle image, const std::string &label) {

    if (!HepEVD::isServerInitialised())
        return;

    if (!isArrayOrList(image))
        throw std::runtime_error("HepEVD: Image must be a 2D array or list");

    const DoubleTable table = getTable(image);

    if (table.rows == 0 || table.cols == 0)
        throw std::runtime_error("HepEVD: Image must have at least one row and column");

    std::vector<std::vector<float>> pixels(table.rows);
    for (size_t i = 0; i < table.rows; i++)
        pixels[i].assign(table.row(i), table.row(i) + table.cols);

    HepEVD::hepEVDLog("Adding a " + std::to_string(table.rows) + "x" + std::to_string(table.cols) +
                      " image to the HepEVD server.");
    HepEVD::getServer()->addImages({HepEVD::MonochromeImage(pixels, label)});
}

} // namespace HepEVD_py
