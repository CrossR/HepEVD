//
// Top level HepEVD server.
//
// Once constructed and given a detector geometry and hits,
// running the server will spin up the event display on
// localhost::HEP_EVD_PORT, or use an environment variable,
// if present.

#ifndef HEP_EVD_SERVER_H
#define HEP_EVD_SERVER_H

#include "config.h"
#include "geometry.h"
#include "hits.h"
#include "marker.h"
#include "particle.h"
#include "state.h"
#include "utils.h"

#include <cctype>
#include <chrono>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <mutex>
#include <set>
#include <shared_mutex>

#include "extern/json.hpp"
using json = nlohmann::json;

#include "extern/httplib.h"
#include "extern/rapidjson/stringbuffer.h"
#include "extern/rapidjson/writer.h"

namespace HepEVD {

class HepEVDServer {
  public:
    HepEVDServer() : m_geometry(), m_eventStates() {
        m_eventStates[m_currentState] = EventState("Initial", {}, {}, {}, {}, {}, "");
    }
    HepEVDServer(const DetectorGeometry &geo, const Hits &hits = {}, const MCHits &mc = {})
        : m_geometry(geo), m_eventStates() {
        m_eventStates[m_currentState] = EventState("Initial", {}, hits, mc, {}, {}, "");
    }
    HepEVDServer(std::string name, const DetectorGeometry &geo = {}, const Hits &hits = {}, const MCHits &mc = {})
        : m_geometry(geo), m_eventStates() {
        m_eventStates[m_currentState] = EventState(name, {}, hits, mc, {}, {}, "");
    }

    ~HepEVDServer() { this->m_eventStates.clear(); }

    // Check if the server is initialised.
    // Technically, all we need is a geometry.
    bool isInitialised() { return this->m_geometry.size() > 0; }

    // Reset the sever.
    // Hits and markers etc. should be cleared, but its unlikely
    // the geometry needs it, so make that optional.
    void resetServer(const bool resetGeo = false) {

        this->m_eventStates.clear();
        this->m_currentState = 0;
        this->m_eventStates[this->m_currentState] = EventState("Initial", {}, {}, {}, {}, {}, "");

        if (resetGeo)
            this->m_geometry.clear();

        return;
    }

    // Less destructive clear function.
    // This will clear the hits, markers, particles, and MC hits,
    // but leave the geometry and event states alone.
    void clearState(const bool clearMCTruth = false) { this->m_eventStates[this->m_currentState].clear(clearMCTruth); }

    // Add a new event state.
    // This will be used to store multiple events, or multiple
    // parts of the same event.
    EventState *getState() { return &this->m_eventStates[this->m_currentState]; }
    void addEventState(std::string name = "", Particles particles = {}, Hits hits = {}, MCHits mcHits = {},
                       Markers markers = {}, Images images = {}, std::string mcTruth = "") {
        this->m_eventStates[this->m_eventStates.size()] =
            EventState(name, particles, hits, mcHits, markers, images, mcTruth);
    }

    // Swap to a different event state.
    void swapEventState(const int state) {
        if (this->m_eventStates.find(state) != this->m_eventStates.end())
            this->m_currentState = state;
    }
    void swapEventState(const std::string name) {
        for (auto &state : this->m_eventStates) {
            if (state.second.m_name == name) {
                this->m_currentState = state.first;
                return;
            }
        }
    }
    void nextEventState() {
        if (this->m_currentState + 1 < this->m_eventStates.size())
            this->m_currentState++;
    }
    void previousEventState() {
        if (this->m_currentState > 0)
            this->m_currentState--;
    }
    int getNumberOfEventStates() { return this->m_eventStates.size(); }
    void setName(const std::string name) { this->getState()->m_name = name; }

    // Start/stop the event display server, blocking until exit is called by the
    // server.
    void startServer();
    void stopServer();

    // GUI configuration.
    GUIConfig *getConfig() { return &this->m_config; }

    // Pass over the required event information.
    // TODO: Verify the information passed over.
    bool addHits(const Hits &inputHits) {
        auto &hits = this->getState()->m_hits;
        hits.insert(hits.end(), inputHits.begin(), inputHits.end());
        this->getState()->invalidateHitCache();
        return true;
    }
    Hits getHits() { return this->getState()->m_hits; }

    // Look up a hit that was already added (directly, or via a Particle) by its ID,
    // so callers can attach properties to it after the fact without holding a pointer.
    // The returned pointer is only valid until hits or particles are next added.
    Hit *getHitById(const std::string &id) { return this->getState()->getHitById(id); }

    bool addMarkers(const Markers &inputMarkers) {
        auto &markers = this->getState()->m_markers;
        markers.insert(markers.end(), inputMarkers.begin(), inputMarkers.end());
        return true;
    }
    Markers getMarkers() { return this->getState()->m_markers; }

    bool addImages(const Images &inputImages) {
        auto &images = this->getState()->m_images;
        images.insert(images.end(), inputImages.begin(), inputImages.end());
        return true;
    }
    Images getImages() { return this->getState()->m_images; }

    bool addParticles(const Particles &inputParticles) {
        auto &particles = this->getState()->m_particles;
        particles.insert(particles.end(), inputParticles.begin(), inputParticles.end());
        this->getState()->invalidateHitCache();
        return true;
    }
    Particles getParticles() { return this->getState()->m_particles; }

    bool addMCHits(const MCHits &inputMCHits) {
        auto &mcHits = this->getState()->m_mcHits;
        mcHits.insert(mcHits.end(), inputMCHits.begin(), inputMCHits.end());
        return true;
    }
    MCHits getMCHits() { return this->getState()->m_mcHits; }

    void setMCTruth(const std::string mcTruth) { this->getState()->m_mcTruth = mcTruth; }

    // The MC truth is slightly unique, in that it should be the same across all states.
    // If there is multiple MC truths that aren't the same, either return the current one,
    // or return an empty string.
    // However, if there is just one in a single event state, just assume that's the one.
    std::string getMCTruth() const {
        std::set<std::string> truths;

        for (const auto &state : this->m_eventStates) {
            if (state.second.m_mcTruth.size() > 0)
                truths.insert(state.second.m_mcTruth);
        }

        if (truths.size() == 1)
            return *truths.begin();

        if (truths.size() > 1)
            return this->currentState().m_mcTruth;

        return "";
    }

  private:
    // Read-only access to the current state, which never inserts into the map
    // (unlike getState()), so is safe to use under a shared lock.
    const EventState &currentState() const { return this->m_eventStates.at(this->m_currentState); }

    // Register the HTTP endpoints. Only done once per server, as httplib
    // appends handlers rather than replacing them.
    void registerRoutes();

    // Serialise a JSON object, adding the state's hits, MC hits and particles.
    // Those are by far the largest parts, so use the faster and more compact
    // RapidJSON output, as the individual endpoints do.
    static std::string withHitArrays(const json &output, const EventState &state) {
        std::string result = output.dump();
        result.pop_back(); // Drop the closing brace, to add more keys.

        if (!output.empty())
            result += ",";

        result += "\"hits\":" + parallel_to_json_array<Hits>(state.m_hits);
        result += ",\"mcHits\":" + parallel_to_json_array<MCHits>(state.m_mcHits);
        result += ",\"particles\":" + parallel_to_json_array<Particles>(state.m_particles);
        result += "}";

        return result;
    }

    httplib::Server m_server;
    bool m_routesRegistered = false;

    // Guards all event state + geometry access from the HTTP handlers, which
    // httplib runs concurrently on a thread pool. GET handlers take a shared
    // lock, anything that mutates takes an exclusive lock.
    mutable std::shared_mutex m_mutex;

    DetectorGeometry m_geometry;
    unsigned int m_currentState = 0;
    EventStates m_eventStates;
    GUIConfig m_config;
};

inline void HepEVDServer::registerRoutes() {
    using namespace httplib;
    using ReadLock = std::shared_lock<std::shared_mutex>;
    using WriteLock = std::unique_lock<std::shared_mutex>;

    if (this->m_routesRegistered)
        return;
    this->m_routesRegistered = true;

    // Every endpoint has two parts:
    // 1. Get: Access the data.
    // 2. Post: Update the data.

    // First, the actual event hits.
    this->m_server.Get("/hits", [this](const Request &, Response &res) {
        ReadLock lock(this->m_mutex);
        res.set_content(parallel_to_json_array<Hits>(this->currentState().m_hits), "application/json");
    });
    this->m_server.Post("/hits", [this](const Request &req, Response &res) {
        try {
            const Hits hits = json::parse(req.body);
            WriteLock lock(this->m_mutex);
            this->addHits(hits);
            res.set_content("OK", "text/plain");
        } catch (const std::exception &e) {
            res.status = 400;
            res.set_content("Error: " + std::string(e.what()), "text/plain");
        }
    });

    // Next, the MC truth hits.
    this->m_server.Get("/mcHits", [this](const Request &, Response &res) {
        ReadLock lock(this->m_mutex);
        res.set_content(parallel_to_json_array<MCHits>(this->currentState().m_mcHits), "application/json");
    });
    this->m_server.Post("/mcHits", [this](const Request &req, Response &res) {
        try {
            const MCHits mcHits = json::parse(req.body);
            WriteLock lock(this->m_mutex);
            this->addMCHits(mcHits);
            res.set_content("OK", "text/plain");
        } catch (const std::exception &e) {
            res.status = 400;
            res.set_content("Error: " + std::string(e.what()), "text/plain");
        }
    });

    // And the MC truth information.
    this->m_server.Get("/mcTruth", [this](const Request &, Response &res) {
        ReadLock lock(this->m_mutex);
        res.set_content(this->getMCTruth(), "text/plain");
    });

    // Then any actual particles.
    this->m_server.Get("/particles", [this](const Request &, Response &res) {
        ReadLock lock(this->m_mutex);
        res.set_content(parallel_to_json_array<Particles>(this->currentState().m_particles), "application/json");
    });
    this->m_server.Post("/particles", [this](const Request &req, Response &res) {
        try {
            const Particles particles = json::parse(req.body);
            WriteLock lock(this->m_mutex);
            this->addParticles(particles);
            res.set_content("OK", "text/plain");
        } catch (const std::exception &e) {
            res.status = 400;
            res.set_content("Error: " + std::string(e.what()), "text/plain");
        }
    });

    // Then, any markers (points, lines, rings, etc.)
    this->m_server.Get("/markers", [this](const Request &, Response &res) {
        ReadLock lock(this->m_mutex);
        res.set_content(json(this->currentState().m_markers).dump(), "application/json");
    });
    this->m_server.Post("/markers", [this](const Request &req, Response &res) {
        try {
            const Markers markers = json::parse(req.body);
            WriteLock lock(this->m_mutex);
            this->addMarkers(markers);
            res.set_content("OK", "text/plain");
        } catch (const std::exception &e) {
            res.status = 400;
            res.set_content("Error: " + std::string(e.what()), "text/plain");
        }
    });

    // Any supplied raw images
    this->m_server.Get("/images", [this](const Request &, Response &res) {
        ReadLock lock(this->m_mutex);
        res.set_content(json(this->currentState().m_images).dump(), "application/json");
    });
    this->m_server.Post("/images", [this](const Request &req, Response &res) {
        try {
            const Images images = json::parse(req.body);
            WriteLock lock(this->m_mutex);
            this->addImages(images);
            res.set_content("OK", "text/plain");
        } catch (const std::exception &e) {
            res.status = 400;
            res.set_content("Error: " + std::string(e.what()), "text/plain");
        }
    });

    // Finally, the detector geometry.
    this->m_server.Get("/geometry", [this](const Request &, Response &res) {
        ReadLock lock(this->m_mutex);
        res.set_content(json(this->m_geometry).dump(), "application/json");
    });
    this->m_server.Post("/geometry", [this](const Request &req, Response &res) {
        try {
            Volumes vols(json::parse(req.body));
            WriteLock lock(this->m_mutex);
            this->m_geometry = DetectorGeometry(vols);
            res.set_content("OK", "text/plain");
        } catch (const std::exception &e) {
            res.status = 400;
            res.set_content("Error: " + std::string(e.what()), "text/plain");
        }
    });

    // Add a top level, dump everything endpoint.
    this->m_server.Get("/stateToJson", [this](const Request &, Response &res) {
        ReadLock lock(this->m_mutex);
        const EventState &state = this->currentState();

        json output;
        output["detectorGeometry"] = this->m_geometry;
        output["markers"] = state.m_markers;
        output["stateInfo"] = state;
        output["config"] = this->m_config;
        res.set_content(withHitArrays(output, state), "application/json");
    });
    this->m_server.Get("/writeOutAllStates", [this](const Request &, Response &res) {
        // This is very different to the rest of the endpoints, as it needs to
        // write out JSON files for each state, rather than just returning the
        // data.

        // This was made because this is only really useful for either saving
        // the current event display state, or for producing data for the
        // GitHub pages version of the event display.

        // We want two things:
        // 1. A top level file that contains 3 things:
        //    - The detector geometry (static, so just define it once)
        //    - The number of states
        //    - An array of states names to a blank string.
        //      The blank string can be filled in later, if needed,
        //      with individual URLs to the state files.
        // 2. A file for each state, containing the full state information.
        ReadLock lock(this->m_mutex);

        // Produce a valid file name from a state name.
        auto getFileName = [](const int i, const std::string &name) {
            std::string formattedName = name;

            // Replace any spaces with underscores.
            std::replace(formattedName.begin(), formattedName.end(), ' ', '_');

            // Remove any non-alphanumeric characters.
            // Cast to unsigned char, as std::isalnum is undefined for negative values.
            formattedName.erase(std::remove_if(formattedName.begin(), formattedName.end(),
                                               [](unsigned char c) { return !std::isalnum(c) && c != '_'; }),
                                formattedName.end());

            return std::to_string(i) + "_" + formattedName + ".json";
        };

        // Populate the top level file.
        json infoFile;
        infoFile["detectorGeometry"] = this->m_geometry;
        infoFile["config"] = this->m_config;
        infoFile["stateInfo"] = this->currentState();
        infoFile["states"] = json::array();

        // Write out a file per non-empty state, using the same index for both
        // the file on disk and the entry in the top level file.
        int numberOfStates(0);

        for (const auto &idStatePair : this->m_eventStates) {
            const EventState &state = idStatePair.second;

            if (state.isEmpty())
                continue;

            const std::string fileName = getFileName(numberOfStates, state.m_name);
            infoFile["states"].push_back({{"name", state.m_name}, {"url", ""}, {"file_name", fileName}});

            json stateFile;
            stateFile["name"] = state.m_name;
            stateFile["markers"] = state.m_markers;
            stateFile["images"] = state.m_images;
            stateFile["mcTruth"] = state.m_mcTruth;

            std::ofstream stateFileOut(fileName);
            stateFileOut << withHitArrays(stateFile, state);

            ++numberOfStates;
        }

        // Add an empty, top level property of "root_url".
        // This can then be used to set a link later, for Gist usage.
        infoFile["root_url"] = "";

        // Now write out the top level file.
        infoFile["numberOfStates"] = numberOfStates;
        std::ofstream infoFileOut("eventDisplayInfo.json");
        infoFileOut << infoFile.dump(4);

        // Alert the user to the files being written out.
        const auto currentDir = getCWD();
        res.set_content("Wrote out event display state files to " + currentDir, "text/plain");
    });

    // State controls...
    this->m_server.Get("/allStateInfo", [this](const Request &, Response &res) {
        ReadLock lock(this->m_mutex);
        res.set_content(json(this->m_eventStates).dump(), "application/json");
    });
    this->m_server.Get("/stateInfo", [this](const Request &, Response &res) {
        ReadLock lock(this->m_mutex);
        json stateInfo = this->currentState();

        // If the current state has no MC truth of its own, fall back to the
        // event wide one. Done on the output only, so this stays a read.
        const auto mcTruth = this->getMCTruth();
        if (mcTruth.size() > 0 && this->currentState().m_mcTruth.size() == 0)
            stateInfo["mcTruth"] = mcTruth;

        res.set_content(stateInfo.dump(), "application/json");
    });
    this->m_server.Get("/swap/id/:id", [this](const Request &req, Response &res) {
        try {
            const int id = std::stoi(req.path_params.at("id"));
            WriteLock lock(this->m_mutex);
            this->swapEventState(id);
            res.set_content("OK", "text/plain");
        } catch (const std::exception &e) {
            res.status = 400;
            res.set_content("Error: " + std::string(e.what()), "text/plain");
        }
    });
    this->m_server.Get("/swap/name/:name", [this](const Request &req, Response &res) {
        try {
            WriteLock lock(this->m_mutex);
            this->swapEventState(req.path_params.at("name"));
            res.set_content("OK", "text/plain");
        } catch (const std::exception &e) {
            res.status = 400;
            res.set_content("Error: " + std::string(e.what()), "text/plain");
        }
    });
    this->m_server.Get("/nextState", [this](const Request &, Response &res) {
        WriteLock lock(this->m_mutex);
        this->nextEventState();
        res.set_content("OK", "text/plain");
    });
    this->m_server.Get("/previousState", [this](const Request &, Response &res) {
        WriteLock lock(this->m_mutex);
        this->previousEventState();
        res.set_content("OK", "text/plain");
    });

    // Management controls...
    this->m_server.Get("/quit", [this](const Request &, Response &) { this->m_server.stop(); });
    this->m_server.Get("/config", [this](const Request &, Response &res) {
        ReadLock lock(this->m_mutex);
        res.set_content(json(this->m_config).dump(), "application/json");
    });

    // Finally, mount the www folder, which contains the actual HepEVD JS code.
    if (!this->m_server.set_mount_point("/", WEB_FOLDER()))
        std::cerr << "HepEVD: Failed to mount web folder: " << WEB_FOLDER() << std::endl;

#ifndef _WIN32
    // httplib defaults to SO_REUSEPORT, which allows binding to a port that is
    // already being listened on. Use SO_REUSEADDR instead, so that a bind to
    // an in-use port fails and we can move on to the next one.
    this->m_server.set_socket_options(
        [](socket_t sock) { httplib::set_socket_opt(sock, SOL_SOCKET, SO_REUSEADDR, 1); });
#endif
}

// Run the actual server, spinning up the API endpoints and serving the
// HTML/JS required for the event display.
inline void HepEVDServer::startServer() {

    const char *noDisplay = std::getenv("HEP_EVD_NO_DISPLAY");
    if (noDisplay && std::string(noDisplay) == "1")
        return;

    this->registerRoutes();

    // Since the port may be in use, keep trying successive ports until one binds.
    const std::string host = HOST();
    const int startPort = EVD_PORT();
    const int maxAttempts = 100;

    int port = startPort;
    bool bound = false;

    for (int attempt = 0; attempt < maxAttempts; ++attempt, ++port) {
        if (this->m_server.bind_to_port(host, port)) {
            bound = true;
            break;
        }

        // A failed bind leaves the httplib server marked as decommissioned,
        // which would make every later bind fail too. stop() resets that.
        this->m_server.stop();
    }

    if (!bound) {
        std::cerr << "HepEVD: Failed to bind to " << host << " on any port in [" << startPort << ", "
                  << startPort + maxAttempts - 1 << "]. Not starting the event display." << std::endl;
        return;
    }

    std::cout << "Starting HepEVD server on http://" << host << ":" << port << "..." << std::endl;

    if (!this->m_server.listen_after_bind()) {
        std::cerr << "HepEVD: Server failed while listening on " << host << ":" << port << "." << std::endl;

        // As above, make sure the server can be started again later.
        this->m_server.stop();
        return;
    }

    std::cout << "Server closed, continuing..." << std::endl;
}

inline void HepEVDServer::stopServer() { this->m_server.stop(); }

}; // namespace HepEVD

#endif // HEP_EVD_SERVER_H
