//
// Hits
//
// A hit represents an actual energy deposition in the detector.
// That is, a position but also information on the sort of hit,
// and associated energy and timing information.
//
// The dimension of a hit can vary: 2D or 3D.
// Then, a given dimension of hit can have sub-classes: A specific 2D view etc.

#ifndef HEP_EVD_HITS_H
#define HEP_EVD_HITS_H

#include "utils.h"

#include "extern/json.hpp"
using json = nlohmann::json;
#include "extern/rapidjson/stringbuffer.h"
#include "extern/rapidjson/writer.h"

#include <map>
#include <ostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace HepEVD {

using HitProperties = std::map<std::tuple<std::string, PropertyType>, double>;

// Forward declare function to write hit properties as JSON.
template <typename WriterType> void writePropertiesJson(WriterType &writer, const HitProperties &properties);

class Hit {
  public:
    Hit() : m_id(getUUID()), m_position(), m_energy(0.0) {}
    Hit(const Position &pos, double e = 0) : m_id(getUUID()), m_position(pos), m_energy(e) {}
    Hit(const PosArray &pos, double e = 0) : m_id(getUUID()), m_position(pos), m_energy(e) {}

    void setDim(const HitDimension &dim) { this->m_position.setDim(dim); }
    void setHitType(const HitType &hitType) { this->m_position.setHitType(hitType); }
    void setLabel(const std::string &str) { this->m_label = str; }
    void setEnergy(double e) { this->m_energy = e; }
    void setPosition(const Position &pos) { this->m_position = pos; }
    void setWidth(const std::string &axis, const float width) { this->m_width.setValue(axis, width); }
    void setColour(const std::string &colour) { this->m_colour = colour; }

    std::string getId() const { return this->m_id; }
    const Position &getPosition() const { return this->m_position; }
    const Position &getWidth() const { return this->m_width; }
    double getEnergy() const { return this->m_energy; }
    HitDimension getDim() const { return this->m_position.dim; }
    HitType getHitType() const { return this->m_position.hitType; }
    const std::string &getColour() const { return this->m_colour; }

    // If no type is specified, the type is assumed to be numeric.
    void addProperties(std::map<std::string, double> props) {
        for (const auto &propValuePair : props)
            this->m_properties.insert({{propValuePair.first, PropertyType::NUMERIC}, propValuePair.second});

        return;
    }

    // Add hit properties with a specified type.
    void addProperties(HitProperties props) {
        for (const auto &propValuePair : props)
            this->m_properties.insert(propValuePair);

        return;
    }

    // RapidJSON serialization, which is faster than nlohmann::json.
    // This is important for the potentially large number of hits.
    template <typename WriterType> void writeJson(WriterType &writer) const {
        writer.StartObject();

        writer.Key("id");
        writer.String(m_id.c_str(), static_cast<rapidjson::SizeType>(m_id.length()));

        writer.Key("position");
        m_position.writeJson(writer);

        if (m_width.x != 1.0 || m_width.y != 1.0 || m_width.z != 1.0) {
            writer.Key("width");
            m_width.writeJson(writer, false);
        }

        writer.Key("energy");
        writeNumber(writer, m_energy);

        if (!m_label.empty()) {
            writer.Key("label");
            writer.String(m_label.c_str(), static_cast<rapidjson::SizeType>(m_label.length()));
        }

        if (!m_properties.empty()) {
            writer.Key("properties");
            writePropertiesJson(writer, m_properties);
        }

        if (!m_colour.empty()) {
            writer.Key("colour");
            writer.String(m_colour.c_str(), static_cast<rapidjson::SizeType>(m_colour.length()));
        }

        writer.EndObject();
    }

    // Fallback JSON serialization using nlohmann::json.
    // Slower, but kept for backwards compatibility.
    friend void to_json(json &j, const Hit &hit) {
        j["id"] = hit.m_id;
        j["position"] = hit.m_position;
        j["width"] = hit.m_width;
        j["energy"] = hit.m_energy;
        j["label"] = hit.m_label;
        j["properties"] = hit.m_properties;
        j["colour"] = hit.m_colour;
    }

    friend void from_json(const json &j, Hit &hit) {
        j.at("id").get_to(hit.m_id);
        j.at("position").get_to(hit.m_position);
        j.at("width").get_to(hit.m_width);
        j.at("energy").get_to(hit.m_energy);
        j.at("label").get_to(hit.m_label);
        j.at("properties").get_to(hit.m_properties);
        j.at("colour").get_to(hit.m_colour);
    }

  protected:
    // Unique identifier for the hit.
    std::string m_id;
    // (x, y, z) position of the hit in the detector.
    Position m_position;
    // (x, y, z) width of the hit in the detector.
    Position m_width = Position({1.0, 1.0, 1.0});
    // Energy deposited in the hit.
    double m_energy;
    // Optional label for the hit.
    std::string m_label;
    // Optional properties for the hit.
    HitProperties m_properties;
    // Optional specific colour for the hit.
    std::string m_colour;
};
using Hits = std::vector<Hit>;

inline void to_json(json &j, const Hits &hits) {

    if (hits.size() == 0) {
        j = json::array();
        return;
    }

    for (const auto &hit : hits) {
        j.push_back(hit);
    }
}

inline void from_json(const json &j, Hits &hits) {
    for (const auto &hit : j) {
        hits.push_back(Hit(hit));
    }
}

// Convenience constructor for MC hits.
class MCHit : public Hit {
  public:
    MCHit() : Hit() {}
    MCHit(const Position &pos, const double energy) : Hit(pos, energy) {}
    MCHit(const Position &pos, const double pdgCode, const double energy) : Hit(pos, energy) {
        this->addProperties({{{"PDG", PropertyType::NUMERIC}, pdgCode}});
    }
    MCHit(const PosArray &pos, const double pdgCode, const double energy) : Hit(pos, energy) {
        this->addProperties({{{"PDG", PropertyType::NUMERIC}, pdgCode}});
    }

    // Overwrites any existing PDG code (addProperties would keep the old one).
    void setPDG(const double pdgCode) { this->m_properties[pdgKey()] = pdgCode; }
    bool hasPDG() const { return this->m_properties.count(pdgKey()) > 0; }
    double getPDG() const { return this->hasPDG() ? this->m_properties.at(pdgKey()) : 0.0; }

    // An MCHit can be constructed without a PDG code, but the web UI expects
    // every MC hit to have one. Rather than dropping those hits, give them a
    // PDG of 0, which is rendered as an unknown particle.
    friend void to_json(json &j, const MCHit &hit) {
        if (hit.hasPDG()) {
            to_json(j, static_cast<const Hit &>(hit));
            return;
        }

        MCHit hitWithPDG(hit);
        hitWithPDG.setPDG(0.0);
        to_json(j, static_cast<const Hit &>(hitWithPDG));
    }

    // Same again, for the faster RapidJSON serialisation.
    template <typename WriterType> void writeJson(WriterType &writer) const {
        if (this->hasPDG()) {
            Hit::writeJson(writer);
            return;
        }

        MCHit hitWithPDG(*this);
        hitWithPDG.setPDG(0.0);
        hitWithPDG.Hit::writeJson(writer);
    }

  private:
    static HitProperties::key_type pdgKey() { return {"PDG", PropertyType::NUMERIC}; }
};
using MCHits = std::vector<MCHit>;

inline void from_json(const json &j, MCHits &hits) {
    for (const auto &hit : j) {
        hits.push_back(MCHit(hit));
    }
}

template <typename WriterType>
inline void writePropertiesJson(WriterType &writer, const HepEVD::HitProperties &properties) {
    writer.StartArray();

    for (const auto &pair : properties) {
        const auto &key_tuple = pair.first;
        const double &value = pair.second;
        const std::string &prop_name = std::get<0>(key_tuple);
        HepEVD::PropertyType prop_type = std::get<1>(key_tuple);

        writer.StartArray();
        writer.StartArray();
        writer.String(prop_name.c_str(), static_cast<rapidjson::SizeType>(prop_name.length()));

        std::string_view type_str = prop_type == HepEVD::PropertyType::NUMERIC ? "NUMERIC" : "CATEGORIC";
        writer.String(type_str.data(), static_cast<rapidjson::SizeType>(type_str.length()));

        writer.EndArray();
        writeNumber(writer, value);
        writer.EndArray();
    }

    writer.EndArray();
}

}; // namespace HepEVD

#endif // HEP_EVD_HITS_H
