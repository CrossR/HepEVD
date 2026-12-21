//
// Light (optical) detector response.
//
// Light detectors (PMTs, SiPMs, etc.) are boxes in the detector, each with a
// time series of responses: when light arrived, and how much (in PE). The web
// UI draws the detectors as boxes, and lets you view the response integrated
// over time, or step or play through it in time bins.
//
// A detector is identified by its box (centre and widths), so adding a
// response for a box that already exists adds to that detector. A detector can
// also be added with no responses, so it is drawn even when it saw no light.
//
// The response is sent to the web UI as columns, like the hit table:
//   {
//     "detectors": {"x": [...], "y": [...], "z": [...],
//                   "xWidth": [...], "yWidth": [...], "zWidth": [...]},
//     "samples":   {"detector": [...], "time": [...], "pe": [...]},
//     "timeUnit":  "us"
//   }
// where each sample's "detector" is an index into the detector columns, and
// the time unit is just the label the UI shows for the times (microseconds
// by default).

#ifndef HEP_EVD_LIGHT_H
#define HEP_EVD_LIGHT_H

#include "json_writer.h"

#include "extern/json.hpp"
using json = nlohmann::json;

#include <array>
#include <cmath>
#include <cstddef>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace HepEVD {

// A single light detector, as a box.
struct LightDetector {
    double x = 0.0, y = 0.0, z = 0.0;
    double xWidth = 1.0, yWidth = 1.0, zWidth = 1.0;

    std::array<double, 6> key() const { return {x, y, z, xWidth, yWidth, zWidth}; }
};

class LightResponse {
  public:
    // Add a detector, or find it if it is already there.
    // Returns the index of the detector.
    size_t addDetector(const LightDetector &detector) {
        for (const double value : detector.key()) {
            if (!std::isfinite(value))
                throw std::invalid_argument("HepEVD: Light detectors need finite positions and widths!");
        }

        const auto [it, inserted] = m_lookup.emplace(detector.key(), m_detectors.size());
        if (inserted)
            m_detectors.push_back(detector);

        return it->second;
    }

    // Add a response to a detector (adding the detector if it is new).
    // Responses without a finite time or PE can't be drawn, so are dropped.
    void addSample(const LightDetector &detector, const double time, const double pe) {
        const size_t index = this->addDetector(detector);

        if (!std::isfinite(time) || !std::isfinite(pe))
            return;

        m_sampleDetector.push_back(index);
        m_sampleTime.push_back(time);
        m_samplePE.push_back(pe);
    }

    // The unit of the sample times, as shown in the UI. Microseconds by default.
    void setTimeUnit(std::string unit) { m_timeUnit = unit.empty() ? DEFAULT_TIME_UNIT : std::move(unit); }
    const std::string &timeUnit() const { return m_timeUnit; }

    // Add everything from another response (e.g. from a second algorithm).
    // If the other response has its own time unit, that is used from now on.
    void merge(const LightResponse &other) {
        if (other.m_timeUnit != DEFAULT_TIME_UNIT)
            m_timeUnit = other.m_timeUnit;

        std::vector<size_t> remap;
        remap.reserve(other.m_detectors.size());
        for (const auto &detector : other.m_detectors)
            remap.push_back(this->addDetector(detector));

        for (size_t i = 0; i < other.m_sampleTime.size(); ++i) {
            m_sampleDetector.push_back(remap[other.m_sampleDetector[i]]);
            m_sampleTime.push_back(other.m_sampleTime[i]);
            m_samplePE.push_back(other.m_samplePE[i]);
        }
    }

    void clear() {
        m_detectors.clear();
        m_lookup.clear();
        m_sampleDetector.clear();
        m_sampleTime.clear();
        m_samplePE.clear();
        m_timeUnit = DEFAULT_TIME_UNIT;
    }

    bool empty() const { return m_detectors.empty(); }
    size_t detectorCount() const { return m_detectors.size(); }
    size_t sampleCount() const { return m_sampleTime.size(); }

    const std::vector<LightDetector> &detectors() const { return m_detectors; }
    const std::vector<size_t> &sampleDetectors() const { return m_sampleDetector; }
    const std::vector<double> &sampleTimes() const { return m_sampleTime; }
    const std::vector<double> &samplePEs() const { return m_samplePE; }

    // Write as the columns described at the top of this file.
    void writeJson(JsonWriter &writer) const {
        auto detectorColumn = [&](const char *name, double LightDetector::*member) {
            writer.key(name);
            writer.startArray();
            for (const auto &detector : m_detectors)
                writer.number(detector.*member);
            writer.endArray();
        };

        writer.startObject();

        writer.key("detectors");
        writer.startObject();
        detectorColumn("x", &LightDetector::x);
        detectorColumn("y", &LightDetector::y);
        detectorColumn("z", &LightDetector::z);
        detectorColumn("xWidth", &LightDetector::xWidth);
        detectorColumn("yWidth", &LightDetector::yWidth);
        detectorColumn("zWidth", &LightDetector::zWidth);
        writer.endObject();

        writer.key("samples");
        writer.startObject();
        writer.key("detector");
        writer.startArray();
        for (const auto index : m_sampleDetector)
            writer.integer(index);
        writer.endArray();
        writer.key("time");
        writer.startArray();
        for (const auto time : m_sampleTime)
            writer.number(time);
        writer.endArray();
        writer.key("pe");
        writer.startArray();
        for (const auto pe : m_samplePE)
            writer.number(pe);
        writer.endArray();
        writer.endObject();

        writer.key("timeUnit");
        writer.string(m_timeUnit);

        writer.endObject();
    }

    // For postData, which sends anything with a to_json.
    friend void to_json(json &j, const LightResponse &light) {
        JsonWriter writer;
        light.writeJson(writer);
        j = json::parse(writer.take());
    }

    // Read the same columns back (the POST /light endpoint takes this form).
    friend void from_json(const json &j, LightResponse &light) {
        LightResponse parsed;

        const auto &det = j.at("detectors");
        const auto &x = det.at("x");
        const size_t numDetectors = x.size();

        for (const char *name : {"y", "z", "xWidth", "yWidth", "zWidth"}) {
            if (det.at(name).size() != numDetectors)
                throw std::invalid_argument("HepEVD: Light detector columns must all be the same length!");
        }

        for (size_t i = 0; i < numDetectors; ++i) {
            LightDetector detector{
                x[i], det.at("y")[i], det.at("z")[i], det.at("xWidth")[i], det.at("yWidth")[i], det.at("zWidth")[i]};
            if (parsed.addDetector(detector) != i)
                throw std::invalid_argument("HepEVD: Light detectors must all be different!");
        }

        if (j.contains("samples")) {
            const auto &samples = j.at("samples");
            const auto &index = samples.at("detector");
            const auto &time = samples.at("time");
            const auto &pe = samples.at("pe");

            if (time.size() != index.size() || pe.size() != index.size())
                throw std::invalid_argument("HepEVD: Light sample columns must all be the same length!");

            for (size_t i = 0; i < index.size(); ++i) {
                const size_t detector = index[i];
                if (detector >= numDetectors)
                    throw std::invalid_argument("HepEVD: Light sample refers to a missing detector!");

                parsed.addSample(parsed.m_detectors[detector], time[i], pe[i]);
            }
        }

        if (j.contains("timeUnit"))
            parsed.setTimeUnit(j.at("timeUnit").get<std::string>());

        light = std::move(parsed);
    }

  private:
    static inline const std::string DEFAULT_TIME_UNIT = "us";

    std::string m_timeUnit = DEFAULT_TIME_UNIT;
    std::vector<LightDetector> m_detectors;
    std::map<std::array<double, 6>, size_t> m_lookup;

    std::vector<size_t> m_sampleDetector;
    std::vector<double> m_sampleTime;
    std::vector<double> m_samplePE;
};

}; // namespace HepEVD

#endif // HEP_EVD_LIGHT_H
