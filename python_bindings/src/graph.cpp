//
// Graph functions for the HepEVD Python Bindings
//

// Standard includes
#include <cmath>
#include <stdexcept>
#include <string>
#include <vector>

// Include the HepEVD header files.
#define HEP_EVD_BASE_HELPER 1
#include "hep_evd.h"

// Local Includes
#include "include/array_list_utils.hpp"
#include "include/graph.hpp"

// Include nanobind
#include <nanobind/nanobind.h>
#include <nanobind/stl/string.h>
#include <nanobind/stl/vector.h>

namespace nb = nanobind;

namespace HepEVD_py {

namespace {

// Check a list has one value per item, or is empty (so there are none).
void checkCount(const std::vector<std::string> &values, const size_t count, const std::string &what) {
    if (!values.empty() && values.size() != count)
        throw std::runtime_error("HepEVD: Got " + std::to_string(values.size()) + " " + what + " for " +
                                 std::to_string(count));
}

// Read a value that is a whole number from 0 to a maximum (inclusive).
size_t wholeNumber(const double value, const size_t maximum, const std::string &what) {
    if (value != std::floor(value) || value < 0 || value > static_cast<double>(maximum))
        throw std::runtime_error("HepEVD: Invalid " + what + " " + std::to_string(value));

    return static_cast<size_t>(value);
}

} // namespace

void add_graph(nb::handle nodes, nb::handle edges, const std::vector<std::string> &nodeColours,
               const std::vector<std::string> &edgeColours, const std::vector<std::string> &ids,
               const std::string &label) {

    if (!HepEVD::isServerInitialised())
        return;

    if (!isArrayOrList(nodes))
        throw std::runtime_error("HepEVD: Graph nodes must be a 2D array or list");
    if (!isArrayOrList(edges))
        throw std::runtime_error("HepEVD: Graph edges must be a 2D array or list");

    const DoubleTable nodeTable = getTable(nodes);
    const DoubleTable edgeTable = getTable(edges);

    if (nodeTable.rows > 0 && nodeTable.cols != 3 && nodeTable.cols != 5)
        throw std::runtime_error("HepEVD: Graph nodes need 3 columns (x, y, z) or 5 (and dimension, view), got " +
                                 std::to_string(nodeTable.cols));
    if (edgeTable.rows > 0 && edgeTable.cols != 2)
        throw std::runtime_error("HepEVD: Graph edges need 2 columns (source, target), got " +
                                 std::to_string(edgeTable.cols));

    checkCount(nodeColours, nodeTable.rows, "node colours");
    checkCount(ids, nodeTable.rows, "node IDs");
    checkCount(edgeColours, edgeTable.rows, "edge colours");

    HepEVD::Graph graph(label);

    for (size_t i = 0; i < nodeTable.rows; i++) {
        const double *row = nodeTable.row(i);

        HepEVD::Position position({row[0], row[1], row[2]});
        if (nodeTable.cols == 5) {
            position.setDim(static_cast<HepEVD::HitDimension>(wholeNumber(row[3], 1, "dimension")));
            position.setHitType(static_cast<HepEVD::HitType>(wholeNumber(row[4], 3, "view")));
        }

        graph.addNode(position, nodeColours.empty() ? "" : nodeColours[i], ids.empty() ? "" : ids[i]);
    }

    for (size_t i = 0; i < edgeTable.rows; i++) {
        const double *row = edgeTable.row(i);
        const size_t last = nodeTable.rows == 0 ? 0 : nodeTable.rows - 1;

        if (nodeTable.rows == 0)
            throw std::runtime_error("HepEVD: Graph edges need nodes to join");

        graph.addEdge(wholeNumber(row[0], last, "edge source"), wholeNumber(row[1], last, "edge target"),
                      edgeColours.empty() ? "" : edgeColours[i]);
    }

    HepEVD::addGraph(graph);
}

} // namespace HepEVD_py
