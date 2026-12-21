// graph.hpp

#ifndef HEP_EVD_PY_GRAPH_HPP
#define HEP_EVD_PY_GRAPH_HPP

// Standard includes
#include <string>
#include <vector>

// Include nanobind headers
#include <nanobind/nanobind.h>
namespace nb = nanobind;

namespace HepEVD_py {

/**
 * Add a graph (nodes, and the edges between them) to the current state.
 *
 * @param nodes A 2D table of (x, y, z) rows, or (x, y, z, dimension, view).
 * @param edges A 2D table of (source, target) rows, of indices into the nodes.
 * @param nodeColours A colour for each node, or none.
 * @param edgeColours A colour for each edge, or none.
 * @param ids An ID for each node, or none.
 * @param label The name of the graph in the UI.
 */
void add_graph(nb::handle nodes, nb::handle edges, const std::vector<std::string> &nodeColours,
               const std::vector<std::string> &edgeColours, const std::vector<std::string> &ids,
               const std::string &label);

} // namespace HepEVD_py

#endif // HEP_EVD_PY_GRAPH_HPP
