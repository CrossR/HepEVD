//
// Marker functions for the HepEVD Python Bindings
//

// Standard includes
#include <array>
#include <map>
#include <string>
#include <vector>

// Include the HepEVD header files.
#define HEP_EVD_BASE_HELPER 1
#include "hep_evd.h"

// Local Includes
#include "include/array_list_utils.hpp"
#include "include/markers.hpp"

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

std::array<double, 3> toArray(const HepEVD::Position &pos) { return {pos.x, pos.y, pos.z}; }

std::string posString(const HepEVD::Position &pos) {
    return "(" + std::to_string(pos.x) + ", " + std::to_string(pos.y) + ", " + std::to_string(pos.z) + ")";
}

} // namespace

void init_marker_classes(nb::module_ &m) {

    nb::class_<HepEVD::Position>(m, "Position", "A 2D/3D position, with its hit dimension and view.")
        .def(nb::init<>())
        .def(nb::init<std::array<double, 3>>(), "xyz"_a)
        .def_rw("x", &HepEVD::Position::x)
        .def_rw("y", &HepEVD::Position::y)
        .def_rw("z", &HepEVD::Position::z)
        .def_rw("dim", &HepEVD::Position::dim)
        .def_rw("hitType", &HepEVD::Position::hitType)
        .def("__repr__", [](const HepEVD::Position &self) { return "Position" + posString(self); });

    // Marker
    nb::class_<HepEVD::Marker>(m, "Marker",
                               "Base class for the markers (Point, Line, Ring): extra shapes drawn on the event.")
        .def(nb::init<>())
        .def(nb::init<std::array<double, 3>>(), "position"_a)
        .def_prop_ro(
            "position", [](const HepEVD::Marker &self) { return toArray(self.getPosition()); },
            "The (x, y, z) position of this marker.")
        .def_prop_rw("colour", &HepEVD::Marker::getColour, &HepEVD::Marker::setColour,
                     "The colour of this marker, as any CSS colour (e.g. 'red' or '#ff0000').")
        .def_prop_rw("label", &HepEVD::Marker::getLabel, &HepEVD::Marker::setLabel,
                     "The label of this marker, shown in the UI.")
        .def("set_colour", &HepEVD::Marker::setColour, "colour"_a, "Set the colour, as any CSS colour.")
        .def("set_label", &HepEVD::Marker::setLabel, "label"_a, "Set the label shown in the UI.")
        .def("set_dim", &HepEVD::Marker::setDim, "dim"_a, "Set the HitDimension (2D or 3D) of this marker.")
        .def("set_hit_type", &HepEVD::Marker::setHitType, "hit_type"_a, "Set the HitType (view) of this marker.");

    // Point
    nb::class_<HepEVD::Point, HepEVD::Marker>(m, "Point", "A single point, e.g. a vertex.")
        .def(nb::init<>())
        .def(nb::init<std::array<double, 3>, HepEVD::HitDimension, HepEVD::HitType>(), "position"_a,
             "dim"_a = HepEVD::THREE_D, "hit_type"_a = HepEVD::GENERAL)
        .def("__repr__",
             [](const HepEVD::Point &self) { return "Point(position=" + posString(self.getPosition()) + ")"; });

    // Line
    nb::class_<HepEVD::Line, HepEVD::Marker>(m, "Line", "A straight line between two points.")
        .def(nb::init<>())
        .def(nb::init<HepEVD::Point, HepEVD::Point>(), "start"_a, "end"_a)
        .def(nb::init<std::array<double, 3>, std::array<double, 3>>(), "start"_a, "end"_a)
        .def_prop_ro(
            "end", [](const HepEVD::Line &self) { return toArray(self.getEnd()); },
            "The (x, y, z) end of this line. The start is `position`.")
        .def("__repr__", [](const HepEVD::Line &self) {
            return "Line(start=" + posString(self.getPosition()) + ", end=" + posString(self.getEnd()) + ")";
        });

    // Ring
    nb::class_<HepEVD::Ring, HepEVD::Marker>(m, "Ring", "A ring around a point, given its inner and outer radius.")
        .def(nb::init<>())
        .def(nb::init<std::array<double, 3>, double, double>(), "center"_a, "inner"_a, "outer"_a)
        .def_prop_ro("inner", &HepEVD::Ring::getInner, "The inner radius.")
        .def_prop_ro("outer", &HepEVD::Ring::getOuter, "The outer radius.")
        .def("__repr__", [](const HepEVD::Ring &self) {
            return "Ring(center=" + posString(self.getPosition()) + ", inner=" + std::to_string(self.getInner()) +
                   ", outer=" + std::to_string(self.getOuter()) + ")";
        });
}

void add_markers(nb::handle markers) {

    if (!HepEVD::isServerInitialised())
        return;

    if (!isArrayOrList(markers))
        throw std::runtime_error("HepEVD: Markers must be an array or list");

    BasicSizeInfo markersSize = getBasicSizeInfo(markers);

    if (markersSize.size() != 1)
        throw std::runtime_error("HepEVD: Markers array must be 1D");

    HepEVD::Markers hepEVDMarkers;

    // For every marker, try casting it to the correct type
    for (int i = 0; i < markersSize[0]; i++) {
        const nb::handle marker = markers[i];

        if (nb::isinstance<HepEVD::Point>(marker))
            hepEVDMarkers.push_back(nb::cast<HepEVD::Point>(marker));
        else if (nb::isinstance<HepEVD::Line>(marker))
            hepEVDMarkers.push_back(nb::cast<HepEVD::Line>(marker));
        else if (nb::isinstance<HepEVD::Ring>(marker))
            hepEVDMarkers.push_back(nb::cast<HepEVD::Ring>(marker));
        else
            throw std::runtime_error("HepEVD: Unknown marker type");
    }

    // Finally, add the markers
    HepEVD::addMarkers(hepEVDMarkers);
}

} // namespace HepEVD_py
