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

#include <future>
#include <map>
#include <ostream>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <utility>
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
    const std::string &getLabel() const { return this->m_label; }
    const HitProperties &getProperties() const { return this->m_properties; }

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

//
// Columnar ("hit table") output.
//
// Rather than one JSON object per hit, which repeats every key for every hit,
// write one array per field:
//
//   {
//     "count": N,
//     "x": [...], "y": [...], "z": [...], "energy": [...],
//     "dim":     {"names": ["3D", "2D"], "index": 0 or [...]},
//     "hitType": {"names": [...], "index": 0 or [...]},
//     "label":   {"names": [...], "index": ...},    (only if any hit has one)
//     "colour":  {"names": [...], "index": ...},    (only if any hit has one)
//     "width":   {"x": [...], "y": [...], "z": [...]},   (only if any are set)
//     "properties": [{"name": ..., "type": ..., "index": [...], "value": [...]}]
//   }
//
// Categorical fields store each distinct value once, plus an index per hit,
// which is a single number when every hit shares the same value. Properties
// are sparse: only the hits that have each property are listed.
//
// This is a lot smaller and faster to read than per-hit objects. The web UI
// turns it back into hit objects (see web/state_format.js).

// Builds up a categorical column, i.e. a list of distinct values, plus the
// index of each hit's value in that list.
class CategoricalColumn {
  public:
    void add(const std::string &value) {
        auto it = m_lookup.find(value);
        if (it == m_lookup.end()) {
            it = m_lookup.emplace(value, m_names.size()).first;
            m_names.push_back(value);
        }
        m_index.push_back(it->second);
    }

    // Is every value the same, empty string? (i.e. there is nothing to write)
    bool allEmpty() const { return m_names.empty() || (m_names.size() == 1 && m_names[0].empty()); }

    template <typename WriterType> void writeJson(WriterType &writer) const {
        writer.StartObject();

        writer.Key("names");
        writer.StartArray();
        for (const auto &name : m_names)
            writer.String(name.c_str(), static_cast<rapidjson::SizeType>(name.length()));
        writer.EndArray();

        writer.Key("index");
        if (m_names.size() <= 1) {
            writer.Uint(0);
        } else {
            writer.StartArray();
            for (const auto index : m_index)
                writer.Uint(index);
            writer.EndArray();
        }

        writer.EndObject();
    }

  private:
    std::vector<std::string> m_names;
    std::unordered_map<std::string, unsigned int> m_lookup;
    std::vector<unsigned int> m_index;
};

// Write the given hits as a hit table. HitT is either Hit or MCHit: every MC
// hit is given a PDG, as the web UI expects one (0 if it is not set).
template <typename HitT, typename WriterType>
void writeHitTable(WriterType &writer, const std::vector<const HitT *> &hits) {
    constexpr bool isMC = std::is_same_v<HitT, MCHit>;
    const size_t numHits = hits.size();

    // 2D positions are drawn in XY, not XZ, as in Position::writeJson.
    auto getXYZ = [](const Position &pos) -> std::array<double, 3> {
        if (pos.dim == TWO_D)
            return {pos.x, pos.z, 0.0};
        return {pos.x, pos.y, pos.z};
    };

    // Write one array of numbers, i.e. the x positions of every hit.
    auto numberColumn = [&hits](auto getValue) {
        rapidjson::StringBuffer buffer;
        rapidjson::Writer<rapidjson::StringBuffer> columnWriter(buffer);
        columnWriter.StartArray();
        for (const auto *hit : hits)
            writeNumber(columnWriter, getValue(*hit));
        columnWriter.EndArray();
        return std::string(buffer.GetString(), buffer.GetSize());
    };

    // Formatting the numbers is the slowest part, so write the position and
    // energy columns in parallel, while the other fields are gathered below.
    // Small tables aren't worth the threads.
    const auto policy = numHits > 10000 ? std::launch::async : std::launch::deferred;
    std::future<std::string> numberColumns[4] = {
        std::async(policy, numberColumn, [&](const HitT &hit) { return getXYZ(hit.getPosition())[0]; }),
        std::async(policy, numberColumn, [&](const HitT &hit) { return getXYZ(hit.getPosition())[1]; }),
        std::async(policy, numberColumn, [&](const HitT &hit) { return getXYZ(hit.getPosition())[2]; }),
        std::async(policy, numberColumn, [](const HitT &hit) { return hit.getEnergy(); }),
    };

    // Then the categorical fields, and the widths, in one pass.
    CategoricalColumn dims, hitTypes, labels, colours;
    bool hasWidth = false;

    // Sparse properties: for each property, the hits that have it, and the values.
    std::map<HitProperties::key_type, std::pair<std::vector<size_t>, std::vector<double>>> properties;

    for (size_t i = 0; i < numHits; i++) {
        const HitT &hit = *hits[i];
        const Position &pos = hit.getPosition();
        const Position &width = hit.getWidth();

        dims.add(pos.dim == TWO_D ? "2D" : "3D");
        hitTypes.add(enumToString(pos.hitType));
        labels.add(hit.getLabel());
        colours.add(hit.getColour());

        if (width.x != 1.0 || width.y != 1.0 || width.z != 1.0)
            hasWidth = true;

        for (const auto &[key, value] : hit.getProperties()) {
            auto &[indices, values] = properties[key];
            indices.push_back(i);
            values.push_back(value);
        }

        if constexpr (isMC) {
            if (!hit.hasPDG()) {
                auto &[indices, values] = properties[{"PDG", PropertyType::NUMERIC}];
                indices.push_back(i);
                values.push_back(0.0);
            }
        }
    }

    writer.StartObject();

    writer.Key("count");
    writer.Uint64(numHits);

    const char *numberColumnNames[4] = {"x", "y", "z", "energy"};
    for (int i = 0; i < 4; i++) {
        const std::string column = numberColumns[i].get();
        writer.Key(numberColumnNames[i]);
        writer.RawValue(column.c_str(), column.size(), rapidjson::kArrayType);
    }

    writer.Key("dim");
    dims.writeJson(writer);
    writer.Key("hitType");
    hitTypes.writeJson(writer);

    if (!labels.allEmpty()) {
        writer.Key("label");
        labels.writeJson(writer);
    }

    if (!colours.allEmpty()) {
        writer.Key("colour");
        colours.writeJson(writer);
    }

    if (hasWidth) {
        const char *axes[3] = {"x", "y", "z"};
        writer.Key("width");
        writer.StartObject();
        for (int axis = 0; axis < 3; axis++) {
            writer.Key(axes[axis]);
            writer.StartArray();
            for (const auto *hit : hits)
                writeNumber(writer, getXYZ(hit->getWidth())[axis]);
            writer.EndArray();
        }
        writer.EndObject();
    }

    writer.Key("properties");
    writer.StartArray();
    for (const auto &[key, indicesValues] : properties) {
        const auto &[name, type] = key;
        const auto &[indices, values] = indicesValues;

        writer.StartObject();
        writer.Key("name");
        writer.String(name.c_str(), static_cast<rapidjson::SizeType>(name.length()));
        writer.Key("type");
        writer.String(type == PropertyType::NUMERIC ? "NUMERIC" : "CATEGORIC");

        writer.Key("index");
        writer.StartArray();
        for (const auto index : indices)
            writer.Uint64(index);
        writer.EndArray();

        writer.Key("value");
        writer.StartArray();
        for (const auto value : values)
            writeNumber(writer, value);
        writer.EndArray();
        writer.EndObject();
    }
    writer.EndArray();

    writer.EndObject();
}

// Convenience overload, for a plain list of hits.
template <typename HitT, typename WriterType> void writeHitTable(WriterType &writer, const std::vector<HitT> &hits) {
    std::vector<const HitT *> hitPtrs;
    hitPtrs.reserve(hits.size());
    for (const auto &hit : hits)
        hitPtrs.push_back(&hit);
    writeHitTable<HitT>(writer, hitPtrs);
}

}; // namespace HepEVD

#endif // HEP_EVD_HITS_H
