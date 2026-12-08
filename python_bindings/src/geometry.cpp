//
// Geometry functions for the HepEVD Python Bindings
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
#include "include/detectors.hpp"
#include "include/geometry.hpp"
#include "include/global.hpp"

// Include nanobind
#include <nanobind/nanobind.h>
#include <nanobind/ndarray.h>
#include <nanobind/stl/string.h>

namespace nb = nanobind;

namespace HepEVD_py {

// Set the current HepEVD geometry.
// Input will either be a string or a list/array of numbers.
void set_geometry(nb::object geometry) {

    if (HepEVD::isServerInitialised(true))
        return;

    HepEVD::Volumes volumes;

    // If the input is a string, check if it is a detector.
    // Otherwise if an array or list, assume it is a list of volumes.
    if (nb::isinstance<nb::str>(geometry)) {
        const std::string name = nb::cast<std::string>(geometry);
        const auto it = detectors.find(name);

        if (it == detectors.end())
            throw std::runtime_error("HepEVD: Unknown detector: " + name);

        volumes = it->second;
    } else if (isArrayOrList(geometry)) {

        // TODO: Extend this to other geometry types.
        const DoubleTable table = getTable(geometry);

        if (table.rows == 0)
            throw std::runtime_error("HepEVD: Geometry array must have at least one volume");

        if (table.cols != 6)
            throw std::runtime_error("HepEVD: Geometry array must be 2D, with 6 columns (x, y, z, dx, dy, dz), not " +
                                     std::to_string(table.cols));

        for (size_t i = 0; i < table.rows; i++) {
            const double *data = table.row(i);
            volumes.push_back(
                HepEVD::BoxVolume(HepEVD::Position({data[0], data[1], data[2]}), data[3], data[4], data[5]));
        }
    } else {
        throw std::runtime_error("HepEVD: Unknown geometry type, must be string or array");
    }

    HepEVD::hepEVDLog("Setting HepEVD geometry with " + std::to_string(volumes.size()) + " volumes.");

    // Register the clear function for the hit map, so we can clear it when we
    // need to. Only once, as the server may be re-created after a full reset.
    if (HepEVD::createServer(HepEVD::DetectorGeometry(volumes)))
        HepEVD::registerClearFunction([]() { pythonHitMap.clear(); });
}

} // namespace HepEVD_py
