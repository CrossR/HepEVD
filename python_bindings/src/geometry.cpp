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
#include <nanobind/stl/array.h>
#include <nanobind/stl/string.h>
#include <nanobind/stl/vector.h>

namespace nb = nanobind;
using namespace nb::literals;

namespace HepEVD_py {

namespace {

std::string posString(const HepEVD::Position &pos) {
    return "(" + std::to_string(pos.x) + ", " + std::to_string(pos.y) + ", " + std::to_string(pos.z) + ")";
}

// Bind one of the trapezoid-like volumes, which share a constructor.
template <typename T> void bindTrapezoid(nb::module_ &m, const char *name, const char *doc) {
    nb::class_<T>(m, name, doc)
        .def(nb::init<const HepEVD::PosArray &, const HepEVD::PosArray &, const HepEVD::PosArray &,
                      const HepEVD::PosArray &, const HepEVD::PosArray &>(),
             "center"_a, "top_left"_a, "top_right"_a, "bottom_left"_a, "bottom_right"_a)
        .def("__repr__",
             [name](const T &self) { return std::string(name) + "(center=" + posString(self.getCenter()) + ")"; });
}

} // namespace

void init_geometry_classes(nb::module_ &m) {

    nb::class_<HepEVD::BoxVolume>(m, "BoxVolume", "A 3D box volume, given by its center and full widths.")
        .def(nb::init<const HepEVD::PosArray &, double, double, double>(), "center"_a, "x_width"_a, "y_width"_a,
             "z_width"_a)
        .def("__repr__", [](const HepEVD::BoxVolume &self) {
            return "BoxVolume(center=" + posString(self.getCenter()) + ", widths=(" + std::to_string(self.getXWidth()) +
                   ", " + std::to_string(self.getYWidth()) + ", " + std::to_string(self.getZWidth()) + "))";
        });

    bindTrapezoid<HepEVD::TrapezoidVolume>(m, "TrapezoidVolume",
                                           "A 3D trapezoid, given by its center and four corners.");
    bindTrapezoid<HepEVD::Rectangle2DVolume>(m, "Rectangle2DVolume",
                                             "A flat 2D rectangle, given by its center and four corners.");
}

std::vector<std::string> list_detectors() {
    std::vector<std::string> names;
    for (const auto &detector : detectors)
        names.push_back(detector.first);
    return names;
}

// Is this a volume object, rather than a row of numbers?
bool isVolume(nb::handle obj) {
    return nb::isinstance<HepEVD::BoxVolume>(obj) || nb::isinstance<HepEVD::TrapezoidVolume>(obj) ||
           nb::isinstance<HepEVD::Rectangle2DVolume>(obj);
}

HepEVD::AllVolumes toVolume(nb::handle obj) {
    // Rectangle2DVolume derives from TrapezoidVolume, so check it first.
    if (nb::isinstance<HepEVD::Rectangle2DVolume>(obj))
        return nb::cast<HepEVD::Rectangle2DVolume>(obj);
    if (nb::isinstance<HepEVD::TrapezoidVolume>(obj))
        return nb::cast<HepEVD::TrapezoidVolume>(obj);
    if (nb::isinstance<HepEVD::BoxVolume>(obj))
        return nb::cast<HepEVD::BoxVolume>(obj);
    throw std::runtime_error("HepEVD: Unknown volume type");
}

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

        if (it == detectors.end()) {
            std::string known;
            for (const auto &detectorName : list_detectors())
                known += (known.empty() ? "" : ", ") + detectorName;
            throw std::runtime_error("HepEVD: Unknown detector: " + name + ". Known detectors are: " + known);
        }

        volumes = it->second;
    } else if (isSequence(geometry) && nb::len(geometry) > 0 && isVolume(geometry[0])) {
        for (nb::handle volume : geometry)
            volumes.push_back(toVolume(volume));
    } else if (isArrayOrList(geometry)) {

        // A table of boxes. Other volume types must be given as objects.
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
