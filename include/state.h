//
// Event state object.
//
// The state contains a snapshot of the current event, including the particles,
// hits, mcHits, markers, and mcTruth. Multiple states can be used to show
// different parts of the same event, or multiple events.

#ifndef HEP_EVD_STATE_H
#define HEP_EVD_STATE_H

#include "config.h"
#include "geometry.h"
#include "graph.h"
#include "hits.h"
#include "image.h"
#include "light.h"
#include "marker.h"
#include "particle.h"

#include "extern/json.hpp"
using json = nlohmann::json;

#include <algorithm>
#include <cctype>
#include <map>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace HepEVD {

// Top level state object, that contains everything about the current state of the
// event. This means we can more easily store multiple events or multiple
// parts of the same event.
class EventState {
  public:
    EventState() : m_name(""), m_particles(), m_hits(), m_mcHits(), m_markers(), m_images(), m_mcTruth("") {}
    EventState(std::string name, Particles particles = {}, Hits hits = {}, MCHits mcHits = {}, Markers markers = {},
               Images images = {}, std::string mcTruth = "")
        : m_name(name), m_particles(particles), m_hits(hits), m_mcHits(mcHits), m_markers(markers), m_images(images),
          m_mcTruth(mcTruth) {}

    bool isEmpty() const {
        return m_name.size() == 0 && m_particles.empty() && m_hits.empty() && m_mcHits.empty() && m_markers.empty() &&
               m_images.empty() && m_light.empty() && m_graphs.empty();
    }

    void clear(const bool resetMCTruth = false) {
        m_name = "";
        m_particles.clear();
        m_hits.clear();
        m_mcHits.clear();
        m_markers.clear();
        m_images.clear();
        m_light.clear();
        m_graphs.clear();

        invalidateHitCache();

        if (resetMCTruth)
            m_mcTruth = "";
    }

    // Find a hit that was previously added (either directly, or as part of a
    // Particle), by its ID, so properties can be attached to it after the
    // fact. Returns nullptr if no such hit exists.
    //
    // The returned pointer is only valid until the hits or particles of this
    // state are next modified.
    //
    // The lookup cache is rebuilt whenever the storage backing any of the hits
    // changes (address or size of any of the underlying vectors), so cached
    // pointers can never refer to memory that has since been reallocated.
    Hit *getHitById(const std::string &id) {
        auto layout = currentHitLayout();

        if (layout != m_hitIdCacheLayout) {
            m_hitIdCache.clear();

            for (auto &hit : m_hits)
                m_hitIdCache[hit.getId()] = &hit;

            for (auto &particle : m_particles)
                for (auto &hit : particle.getHits())
                    m_hitIdCache[hit.getId()] = &hit;

            m_hitIdCacheLayout = std::move(layout);
        }

        const auto it = m_hitIdCache.find(id);
        return it == m_hitIdCache.end() ? nullptr : it->second;
    }

    // Drop the hit ID lookup cache. Should be called after any modification
    // of the hits or particles.
    void invalidateHitCache() {
        m_hitIdCache.clear();
        m_hitIdCacheLayout.clear();
    }

    // Only need a to JSON method, as we don't need to read in the state.
    // We also only want to pass the metadata, not the actual data.
    friend void to_json(json &j, const EventState &state) {
        j = {{"name", state.m_name},
             {"particles", state.m_particles.size()},
             {"hits", state.m_hits.size()},
             {"mcHits", state.m_mcHits.size()},
             {"markers", state.m_markers.size()},
             {"images", state.m_images.size()},
             {"lightDetectors", state.m_light.detectorCount()},
             {"graphs", state.m_graphs.size()},
             {"mcTruth", state.m_mcTruth}};
    }

    std::string m_name;
    Particles m_particles;
    Hits m_hits;
    MCHits m_mcHits;
    Markers m_markers;
    Images m_images;
    LightResponse m_light;
    Graphs m_graphs;
    std::string m_mcTruth;

  private:
    using HitLayout = std::vector<std::pair<const void *, size_t>>;

    HitLayout currentHitLayout() const {
        HitLayout layout;
        layout.reserve(m_particles.size() + 2);
        layout.emplace_back(m_hits.data(), m_hits.size());
        layout.emplace_back(m_particles.data(), m_particles.size());
        for (const auto &particle : m_particles)
            layout.emplace_back(particle.getHits().data(), particle.getHits().size());
        return layout;
    }

    std::unordered_map<std::string, Hit *> m_hitIdCache;
    HitLayout m_hitIdCacheLayout;
};

using EventStates = std::map<int, EventState>;

inline void to_json(json &j, const EventStates &states) {
    for (const auto &state : states) {
        // Don't include empty states.
        if (state.second.m_hits.size() == 0 && state.second.m_mcHits.size() == 0 &&
            state.second.m_markers.size() == 0 && state.second.m_particles.size() == 0 &&
            state.second.m_light.empty() && state.second.m_graphs.empty())
            continue;
        j.push_back({{"id", state.first}, {"state", state.second}});
    }
}

// Configuration for the GUI, such as what to show and what not to show.
// This is only really useful when you want to overwrite some default settings in the GUI.
// For example, you may know you do not need a 2D view, so you can turn it off.
// Or edit default materials and colors.
class GUIConfig {
  public:
    GUIConfig() {}

    struct Material {
        std::string colour;
        float opacity = 0.0;
        float size = 0.0;

        NLOHMANN_DEFINE_TYPE_INTRUSIVE(Material, colour, opacity, size);
    };

    bool show2D = true;
    bool show3D = true;
    bool showParticleMenu = true;

    bool disableMouseOver = false;

    Material hits;

    void set(const std::string &key, const std::string &value) {

        std::string keyLower = key;
        std::transform(keyLower.begin(), keyLower.end(), keyLower.begin(),
                       [](unsigned char c) { return std::tolower(c); });

        if (keyLower == "show2d")
            show2D = value == "True" || value == "1";
        else if (keyLower == "show3d")
            show3D = value == "True" || value == "1";
        else if (keyLower == "disablemouseover")
            disableMouseOver = value == "True" || value == "1";
        else if (keyLower == "hitcolour")
            hits.colour = value;
        else if (keyLower == "hitopacity")
            hits.opacity = std::stof(value);
        else if (keyLower == "hitsize")
            hits.size = std::stof(value);
        else if (keyLower == "showparticlemenu")
            showParticleMenu = value == "True" || value == "1";
        else
            throw std::runtime_error("HepEVD: Unknown config key: " + key);
    }

    // Only need a to JSON method, as we don't need to read in the state.
    // We also only want to pass the metadata, not the actual data.
    NLOHMANN_DEFINE_TYPE_INTRUSIVE(GUIConfig, show2D, show3D, hits, disableMouseOver, showParticleMenu);
};

} // namespace HepEVD

#endif
