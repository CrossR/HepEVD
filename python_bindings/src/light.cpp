//
// Light detector functions for the HepEVD Python Bindings
//

// Standard includes
#include <stdexcept>
#include <string>

// Include the HepEVD header files.
#define HEP_EVD_BASE_HELPER 1
#include "hep_evd.h"

// Local Includes
#include "include/array_list_utils.hpp"
#include "include/light.hpp"

// Include nanobind
#include <nanobind/nanobind.h>

namespace nb = nanobind;

namespace HepEVD_py {

namespace {

// Read a table, checking it has the right number of columns.
DoubleTable readLightTable(nb::handle table, const size_t columns, const std::string &description) {
    if (!isArrayOrList(table))
        throw std::runtime_error("HepEVD: " + description + " must be a 2D array or list");

    DoubleTable result = getTable(table);

    if (result.rows > 0 && result.cols != columns)
        throw std::runtime_error("HepEVD: " + description + " needs " + std::to_string(columns) + " columns, got " +
                                 std::to_string(result.cols));

    return result;
}

HepEVD::LightDetector detectorFromRow(const double *row) {
    return HepEVD::LightDetector{row[0], row[1], row[2], row[3], row[4], row[5]};
}

} // namespace

void add_light_detectors(nb::handle detectors) {

    if (!HepEVD::isServerInitialised())
        return;

    const DoubleTable table = readLightTable(detectors, 6, "Light detectors (x, y, z, x_width, y_width, z_width)");

    HepEVD::LightResponse light;
    for (size_t i = 0; i < table.rows; i++)
        light.addDetector(detectorFromRow(table.row(i)));

    HepEVD::addLight(light);
}

void add_light(nb::handle responses, const std::string &timeUnit) {

    if (!HepEVD::isServerInitialised())
        return;

    const DoubleTable table =
        readLightTable(responses, 8, "Light responses (x, y, z, x_width, y_width, z_width, time, pe)");

    HepEVD::LightResponse light;
    light.setTimeUnit(timeUnit);
    for (size_t i = 0; i < table.rows; i++) {
        const double *row = table.row(i);
        light.addSample(detectorFromRow(row), row[6], row[7]);
    }

    HepEVD::addLight(light);
}

} // namespace HepEVD_py
