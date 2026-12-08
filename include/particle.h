//
// Particles
//
// Represent a particle, and any associated children.

#ifndef HEP_EVD_HIERARCHIES_H
#define HEP_EVD_HIERARCHIES_H

#include "hits.h"
#include "marker.h"
#include "utils.h"

#include "extern/json.hpp"
using json = nlohmann::json;

#include <map>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

namespace HepEVD {

enum InteractionType { BEAM, COSMIC, NEUTRINO, OTHER };
NLOHMANN_JSON_SERIALIZE_ENUM(InteractionType,
                             {{BEAM, "Beam"}, {COSMIC, "Cosmic"}, {NEUTRINO, "Neutrino"}, {OTHER, "Other"}});

enum RenderType { PARTICLE, TRACK, SHOWER };
NLOHMANN_JSON_SERIALIZE_ENUM(RenderType, {{PARTICLE, "Particle"}, {TRACK, "Track"}, {SHOWER, "Shower"}});

// Represent a single particle in the event.
class Particle {
  public:
    Particle() : m_hits({}), m_label(""), m_id(getUUID()), m_parentID(""), m_childIDs({}) {}
    Particle(const Hits &hits, const std::string id = "", const std::string &label = "")
        : m_hits(hits), m_label(label), m_id(id), m_parentID(""), m_childIDs({}) {
        if (id.empty())
            m_id = getUUID();
    }

    double getEnergy() const {
        double energy = 0.0;
        for (const auto &hit : this->m_hits)
            energy += hit.getEnergy();
        return energy;
    }

    unsigned int getNHits() const { return this->m_hits.size(); }
    std::string getLabel() const { return this->m_label; }
    std::string getID() const { return this->m_id; }
    void setLabel(const std::string &label) { this->m_label = label; }

    Hits &getHits() { return this->m_hits; }
    const Hits &getHits() const { return this->m_hits; }

    void setVertices(const Markers &vertices) {
        // Check that the markers are all Point-type.
        for (const auto &marker : vertices) {
            if (!std::holds_alternative<Point>(marker)) {
                throw std::invalid_argument("All markers must be of type Point");
            }
        }

        this->m_vertices = vertices;
    }
    Markers getVertices() const { return this->m_vertices; }

    void setParentID(const std::string parentID) { this->m_parentID = parentID; }
    std::string getParentID() const { return this->m_parentID; }

    void setChildIDs(const std::vector<std::string> &childIDs) { this->m_childIDs = childIDs; }
    void addChild(const std::string childID) { this->m_childIDs.push_back(childID); }
    const std::vector<std::string> &getChildIDs() const { return this->m_childIDs; }

    void setPrimary(bool primary) { this->m_primary = primary; }
    bool getPrimary() const { return this->m_primary; }

    void setInteractionType(InteractionType interactionType) { this->m_interactionType = interactionType; }
    InteractionType getInteractionType() const { return this->m_interactionType; }

    void setRenderType(RenderType renderType) { this->m_renderType = renderType; }
    RenderType getRenderType() const { return this->m_renderType; }

    // Fast JSON output (see json_writer.h), which is far quicker than nlohmann::json.
    //
    // This leaves out the hits, as they are written for every particle at
    // once, as one hit table (see writeParticleTable).
    void writeJson(JsonWriter &writer) const {
        writer.startObject();

        writer.key("id");
        writer.string(m_id);

        writer.key("label");
        writer.string(m_label);

        writer.key("vertices");
        writer.startArray();
        for (const auto &marker : m_vertices) {
            const Point &point = std::get<Point>(marker);
            point.writeJson(writer);
        }
        writer.endArray();

        writer.key("primary");
        writer.boolean(m_primary);

        writer.key("interactionType");
        const std::string &interactionTypeString = enumToString(m_interactionType);
        writer.string(interactionTypeString);

        writer.key("renderType");
        const std::string &renderTypeString = enumToString(m_renderType);
        writer.string(renderTypeString);

        writer.key("parentID");
        writer.string(m_parentID);

        writer.key("childIDs");
        writer.startArray();
        for (const auto &childID : m_childIDs) {
            writer.string(childID);
        }
        writer.endArray();

        writer.endObject();
    }

    // Define to_json and from_json for Particle.
    friend void to_json(json &j, const Particle &particle) {
        j["id"] = particle.m_id;
        j["label"] = particle.m_label;
        j["hits"] = particle.m_hits;
        j["vertices"] = particle.m_vertices;
        j["primary"] = particle.m_primary;
        j["interactionType"] = particle.m_interactionType;
        j["renderType"] = particle.m_renderType;
        j["parentID"] = particle.m_parentID;
        j["childIDs"] = particle.m_childIDs;
    }

    friend void from_json(const json &j, Particle &particle) {
        j.at("id").get_to(particle.m_id);
        j.at("label").get_to(particle.m_label);
        j.at("hits").get_to(particle.m_hits);
        j.at("vertices").get_to(particle.m_vertices);
        j.at("primary").get_to(particle.m_primary);
        j.at("interactionType").get_to(particle.m_interactionType);
        j.at("renderType").get_to(particle.m_renderType);
        j.at("parentID").get_to(particle.m_parentID);
        j.at("childIDs").get_to(particle.m_childIDs);
    }

  private:
    Hits m_hits;
    Markers m_vertices;
    std::string m_label;
    std::string m_id;

    bool m_primary = false;
    InteractionType m_interactionType = InteractionType::OTHER;

    // How to render the particle.
    // Default is PARTICLE, but can also be TRACK, SHOWER.
    RenderType m_renderType = RenderType::PARTICLE;

    // Lets just assume that the IDs are enough, and the list of particles
    // is available by the consumer (i.e. the Web UI). Less contained (could
    // instead have pointers to the parent/children), but easier to manage and
    // easier to serialise.
    std::string m_parentID;
    std::vector<std::string> m_childIDs;
};
using Particles = std::vector<Particle>;

// Write particles in the columnar form:
//
//   {
//     "info": [{id, label, vertices, ...}, ...],  (each particle, without hits)
//     "hits": <hit table>,                        (every particle's hits)
//     "offsets": [0, n1, n1 + n2, ...]            (particle i has hits [offsets[i], offsets[i + 1]))
//   }
inline void writeParticleTable(JsonWriter &writer, const Particles &particles) {
    std::vector<const Hit *> hits;
    std::vector<size_t> offsets = {0};

    for (const auto &particle : particles) {
        for (const auto &hit : particle.getHits())
            hits.push_back(&hit);
        offsets.push_back(hits.size());
    }

    writer.startObject();

    writer.key("info");
    writer.startArray();
    for (const auto &particle : particles)
        particle.writeJson(writer);
    writer.endArray();

    writer.key("hits");
    writeHitTable<Hit>(writer, hits);

    writer.key("offsets");
    writer.startArray();
    for (const auto offset : offsets)
        writer.integer(offset);
    writer.endArray();

    writer.endObject();
}

inline void to_json(json &j, const Particles &particles) {

    if (particles.size() == 0) {
        j = json::array();
        return;
    }

    for (const auto &particle : particles) {
        j.push_back(particle);
    }
}

inline void from_json(const json &j, Particles &particles) {
    for (const auto &particle : j) {
        particles.push_back(Particle(particle));
    }
}

}; // namespace HepEVD

#endif // HEP_EVD_HIERARCHIES_H
