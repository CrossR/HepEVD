//
// Graphs
//
// A graph is nodes and the edges between them: nodes are points (positions,
// just like hits) and an edge joins two nodes, by their index. Nodes and edges
// can each have a colour (any CSS colour, e.g. "red" or "#ff8800"), and nodes
// can have an ID, such as the ID of the particle or cluster they stand for.
//
// A node is drawn in the view of its dimension and hit type (as hits and
// markers are), and an edge is only drawn when both its nodes are.
//
// Graphs are sent to the web UI as columns, like the hit table:
//   {
//     "label": "...",
//     "nodes": {"count": n, "x": [...], "y": [...], "z": [...],
//               "dim": {names, index}, "hitType": {names, index},
//               "colour": {names, index},    (only if any are set)
//               "id": [...]},                (only if any are set)
//     "edges": {"count": m, "source": [...], "target": [...],
//               "colour": {names, index}}    (only if any are set)
//   }
// where {names, index} is a categorical column (see CategoricalColumn), and
// 2D nodes are written with y and z swapped, as for hits.

#ifndef HEP_EVD_GRAPH_H
#define HEP_EVD_GRAPH_H

#include "hits.h"
#include "json_writer.h"
#include "utils.h"

#include "extern/json.hpp"
using json = nlohmann::json;

#include <cmath>
#include <cstddef>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace HepEVD {

struct GraphNode {
    Position position;
    std::string colour;
    std::string id;
};

struct GraphEdge {
    size_t source = 0;
    size_t target = 0;
    std::string colour;
};

class Graph {
  public:
    Graph() {}
    explicit Graph(std::string label) : m_label(std::move(label)) {}

    // Add a node, which returns the node's index, to use for edges.
    size_t addNode(const Position &position, std::string colour = "", std::string id = "") {
        if (!std::isfinite(position.x) || !std::isfinite(position.y) || !std::isfinite(position.z))
            throw std::invalid_argument("HepEVD: Graph node positions must be finite numbers!");

        m_nodes.push_back({position, std::move(colour), std::move(id)});
        return m_nodes.size() - 1;
    }

    // A 3D node.
    size_t addNode(const double x, const double y, const double z, std::string colour = "", std::string id = "") {
        return this->addNode(Position({x, y, z}), std::move(colour), std::move(id));
    }

    // Join two nodes (by index) with an edge.
    void addEdge(const size_t source, const size_t target, std::string colour = "") {
        if (source >= m_nodes.size() || target >= m_nodes.size())
            throw std::out_of_range("HepEVD: Graph edges must join nodes that have been added (" +
                                    std::to_string(source) + " -> " + std::to_string(target) + ", with " +
                                    std::to_string(m_nodes.size()) + " nodes)");

        m_edges.push_back({source, target, std::move(colour)});
    }

    void setLabel(const std::string &label) { m_label = label; }
    const std::string &getLabel() const { return m_label; }

    const std::vector<GraphNode> &nodes() const { return m_nodes; }
    const std::vector<GraphEdge> &edges() const { return m_edges; }
    size_t nodeCount() const { return m_nodes.size(); }
    size_t edgeCount() const { return m_edges.size(); }
    bool empty() const { return m_nodes.empty(); }

    // Write as the columns described at the top of this file.
    void writeJson(JsonWriter &writer) const {
        writer.startObject();

        writer.key("label");
        writer.string(m_label);

        // The nodes...
        CategoricalColumn dims, hitTypes, nodeColours;
        bool hasIds = false;

        writer.key("nodes");
        writer.startObject();
        writer.key("count");
        writer.integer(m_nodes.size());

        for (int axis = 0; axis < 3; ++axis) {
            writer.key(axis == 0 ? "x" : axis == 1 ? "y" : "z");
            writer.startArray();
            for (const auto &node : m_nodes) {
                const Position &pos = node.position;

                // 2D positions are drawn in XY, not XZ, as in Position::writeJson.
                if (pos.dim == TWO_D)
                    writer.number(axis == 0 ? pos.x : axis == 1 ? pos.z : 0.0);
                else
                    writer.number(axis == 0 ? pos.x : axis == 1 ? pos.y : pos.z);
            }
            writer.endArray();
        }

        for (const auto &node : m_nodes) {
            dims.add(node.position.dim == TWO_D ? "2D" : "3D");
            hitTypes.add(enumToString(node.position.hitType));
            nodeColours.add(node.colour);
            hasIds = hasIds || !node.id.empty();
        }

        writer.key("dim");
        dims.writeJson(writer);
        writer.key("hitType");
        hitTypes.writeJson(writer);

        if (!nodeColours.allEmpty()) {
            writer.key("colour");
            nodeColours.writeJson(writer);
        }

        if (hasIds) {
            writer.key("id");
            writer.startArray();
            for (const auto &node : m_nodes)
                writer.string(node.id);
            writer.endArray();
        }
        writer.endObject();

        // ...then the edges.
        CategoricalColumn edgeColours;
        for (const auto &edge : m_edges)
            edgeColours.add(edge.colour);

        writer.key("edges");
        writer.startObject();
        writer.key("count");
        writer.integer(m_edges.size());

        writer.key("source");
        writer.startArray();
        for (const auto &edge : m_edges)
            writer.integer(edge.source);
        writer.endArray();

        writer.key("target");
        writer.startArray();
        for (const auto &edge : m_edges)
            writer.integer(edge.target);
        writer.endArray();

        if (!edgeColours.allEmpty()) {
            writer.key("colour");
            edgeColours.writeJson(writer);
        }
        writer.endObject();

        writer.endObject();
    }

    // For postData, which sends anything with a to_json.
    friend void to_json(json &j, const Graph &graph) {
        JsonWriter writer;
        graph.writeJson(writer);
        j = json::parse(writer.take());
    }

    // Read the same columns back (the POST /graphs endpoint takes this form).
    friend void from_json(const json &j, Graph &graph) {
        Graph parsed;
        j.at("label").get_to(parsed.m_label);

        const auto &nodes = j.at("nodes");
        const size_t count = nodes.at("count");

        for (const char *name : {"x", "y", "z"}) {
            if (nodes.at(name).size() != count)
                throw std::invalid_argument("HepEVD: Graph node columns must all be the same length!");
        }

        for (size_t i = 0; i < count; ++i) {
            GraphNode node;
            node.position.dim = json(categoricalValue(nodes.at("dim"), i, count)).get<HitDimension>();
            node.position.hitType = json(categoricalValue(nodes.at("hitType"), i, count)).get<HitType>();

            // Undo the swap of y and z for 2D nodes.
            node.position.x = nodes.at("x")[i];
            if (node.position.dim == TWO_D) {
                node.position.y = 0.0;
                node.position.z = nodes.at("y")[i];
            } else {
                node.position.y = nodes.at("y")[i];
                node.position.z = nodes.at("z")[i];
            }

            if (nodes.contains("colour"))
                node.colour = categoricalValue(nodes.at("colour"), i, count);
            if (nodes.contains("id")) {
                if (nodes.at("id").size() != count)
                    throw std::invalid_argument("HepEVD: Graph node IDs must be one per node!");
                node.id = nodes.at("id")[i];
            }

            parsed.m_nodes.push_back(std::move(node));
        }

        const auto &edges = j.at("edges");
        const size_t edgeCount = edges.at("count");
        if (edges.at("source").size() != edgeCount || edges.at("target").size() != edgeCount)
            throw std::invalid_argument("HepEVD: Graph edge columns must all be the same length!");

        for (size_t i = 0; i < edgeCount; ++i) {
            const auto &source = edges.at("source")[i];
            const auto &target = edges.at("target")[i];
            if (!source.is_number_unsigned() || !target.is_number_unsigned())
                throw std::invalid_argument("HepEVD: Graph edges must join nodes by whole, positive indices!");

            parsed.addEdge(source.get<size_t>(), target.get<size_t>(),
                           edges.contains("colour") ? categoricalValue(edges.at("colour"), i, edgeCount) : "");
        }

        graph = std::move(parsed);
    }

  private:
    // The value at an index of a categorical column: {names, index}, where
    // index is one number for every value, or a number each.
    static std::string categoricalValue(const json &column, const size_t i, const size_t count) {
        const auto &index = column.at("index");

        if (index.is_number())
            return column.at("names").at(index.get<size_t>());

        if (index.size() != count)
            throw std::invalid_argument("HepEVD: Graph categorical columns must be one value per item!");

        return column.at("names").at(index[i].get<size_t>());
    }

    std::string m_label;
    std::vector<GraphNode> m_nodes;
    std::vector<GraphEdge> m_edges;
};

using Graphs = std::vector<Graph>;

}; // namespace HepEVD

#endif // HEP_EVD_GRAPH_H
