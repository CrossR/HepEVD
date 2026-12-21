#include "hep_evd.h"

#include <array>
#include <cmath>
#include <iostream>
#include <map>
#include <random>
#include <string>

int main(void) {

    using namespace HepEVD;

    Hits hits;
    MCHits mcHits;

    BoxVolume volume1(Position({-182.954544067, 0, 696.293762207}), 359.415008545, 1207.84753418, 1394.33996582);
    BoxVolume volume2(Position({182.954544067, 0, 696.293762207}), 359.415008545, 1207.84753418, 1394.33996582);
    Volumes vols({volume1, volume2});

    std::random_device rd;
    std::mt19937 gen(rd());

    std::uniform_real_distribution<float> disX(-350, 350);
    std::uniform_real_distribution<float> disY(-600, 600);
    std::uniform_real_distribution<float> disZ(0, 1300);

    std::uniform_real_distribution<float> disProb(0, 1);

    const std::vector<double> pdgCodes({11, 13});
    std::uniform_int_distribution<> disPdg(0, 1);

    for (unsigned int i = 0; i < 25000; ++i) {

        const double x = disX(gen);
        const double y = disY(gen);
        const double z = disZ(gen);
        const double e = x + y + z;

        Hit hit(Position({x, y, z}), e);
        MCHit mcHit(Position({disX(gen), disY(gen), disZ(gen)}), pdgCodes[disPdg(gen)], e);

        std::map<std::string, double> properties;

        if (x < -250.0)
            properties["Left"] = 1.0f;
        if (x > 250.0)
            properties["Right"] = 1.0f;

        if (y < -500.0)
            properties["Bottom"] = 1.0f;
        if (y > 500.0)
            properties["Top"] = 1.0f;

        if (z < 100.0)
            properties["Front"] = 1.0f;
        if (z > 1200.0)
            properties["Back"] = 1.0f;

        hit.addProperties(properties);
        hits.push_back(hit);
        mcHits.push_back(mcHit);
    }

    // Repeat for the 2D views
    disX = std::uniform_real_distribution<float>(-350, 350);
    disZ = std::uniform_real_distribution<float>(0, 1300);
    std::array<HitType, 3> views({TWO_D_U, TWO_D_V, TWO_D_W});

    for (unsigned int i = 0; i < 3; ++i) {
        for (unsigned int j = 0; j < 5000; ++j) {
            const double x = disX(gen);
            const double z = disZ(gen);
            const double e = x + z;

            Hit hit(Position({x, 0.f, z}), e);
            hit.setDim(TWO_D);
            hit.setHitType(views[i]);
            hits.push_back(hit);

            MCHit mcHit(Position({disX(gen), 0.f, disZ(gen)}), pdgCodes[disPdg(gen)], e);
            mcHit.setDim(TWO_D);
            mcHit.setHitType(views[i]);
            mcHits.push_back(mcHit);
        }
    }

    Ring ring({0.0, 0.0, 0.0}, 1.0, 1.5);
    Point point({0.0, 0.0, 0.0});
    ring.setDim(TWO_D);
    point.setDim(TWO_D);
    Markers markers({ring, point});

    // Some light detectors, on the two walls of the detector, with a flash of
    // light that moves across them and fades away. Each response is a time (us)
    // and a size (PE), and detectors that saw nothing are still drawn.
    LightResponse light;
    for (int row = 0; row < 6; ++row) {
        for (int column = 0; column < 4; ++column) {
            for (const double wall : {-365.0, 365.0}) {
                const LightDetector detector{wall, -450.0 + row * 180.0, 200.0 + column * 300.0, 4.0, 30.0, 60.0};
                const double distance = std::hypot(detector.y - 0.0, detector.z - 650.0);

                light.addDetector(detector);
                if (distance > 700.0)
                    continue;

                for (int sample = 0; sample < 8; ++sample)
                    light.addSample(detector, 50.0 + distance / 10.0 + sample * 20.0,
                                    1000.0 * std::exp(-distance / 200.0) * std::exp(-sample * 0.5));
            }
        }
    }

    // A graph is nodes and the edges between them, which can each have a
    // colour. Nodes can also have an ID, such as the ID of a particle.
    // Here, some random nodes are joined to the ones close to them.
    Graph graph("Similarity");
    std::vector<PosArray> graphNodes;
    for (unsigned int i = 0; i < 40; ++i) {
        graphNodes.push_back({disX(gen), disY(gen), disZ(gen)});
        graph.addNode(graphNodes.back()[0], graphNodes.back()[1], graphNodes.back()[2],
                      graphNodes.back()[0] < 0 ? "orange" : "purple", "node_" + std::to_string(i));
    }
    for (size_t i = 0; i < graphNodes.size(); ++i) {
        for (size_t j = i + 1; j < graphNodes.size(); ++j) {
            const double distance = std::hypot(graphNodes[i][0] - graphNodes[j][0], graphNodes[i][1] - graphNodes[j][1],
                                               graphNodes[i][2] - graphNodes[j][2]);
            if (distance < 400.0)
                graph.addEdge(i, j, distance < 200.0 ? "red" : "blue");
        }
    }

    // Now, lets POST this data to the server.
    if (!postData("/hits", hits)) {
        std::cout << "Error posting hits" << std::endl;
        return 1;
    }
    if (!postData("/mcHits", mcHits)) {
        std::cout << "Error posting MC hits" << std::endl;
        return 1;
    }
    if (!postData("/geometry", vols)) {
        std::cout << "Error posting volumes" << std::endl;
        return 1;
    }
    if (!postData("/markers", markers)) {
        std::cout << "Error posting markers" << std::endl;
        return 1;
    }
    if (!postData("/light", light)) {
        std::cout << "Error posting light" << std::endl;
        return 1;
    }
    if (!postData("/graphs", Graphs({graph}))) {
        std::cout << "Error posting graph" << std::endl;
        return 1;
    }

    return 0;
}
