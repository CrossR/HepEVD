//
// LArSoft Helpers
//
// High-level helpers, optionally included with LArSoft.
// Given a LArSoft module handle, these helpers can be used to
// easily add data to the HepEVD server.

#ifndef HEP_EVD_LARSOFT_HELPERS_H
#define HEP_EVD_LARSOFT_HELPERS_H

#include <algorithm>
#include <map>
#include <string>

// Core Includes
#include "art/Framework/Core/EDAnalyzer.h"
#include "art/Framework/Core/ModuleMacros.h"
#include "art/Framework/Principal/Event.h"
#include "art/Framework/Principal/Handle.h"
#include "art/Framework/Principal/Run.h"
#include "art/Framework/Principal/SubRun.h"
#include "canvas/Persistency/Common/FindManyP.h"
#include "canvas/Persistency/Common/FindOneP.h"
#include "canvas/Utilities/InputTag.h"
#include "fhiclcpp/ParameterSet.h"
#include "messagefacility/MessageLogger/MessageLogger.h"

// Various LArSoft Objects...
// Detector..
#include "larcore/Geometry/Geometry.h"
#include "larcore/Geometry/WireReadout.h"
#include "lardata/DetectorInfoServices/DetectorPropertiesService.h"
#include "lardataobj/AnalysisBase/BackTrackerMatchingData.h"
// Reco...
#include "lardataobj/RecoBase/Cluster.h"
#include "lardataobj/RecoBase/Hit.h"
#include "lardataobj/RecoBase/PFParticle.h"
#include "lardataobj/RecoBase/SpacePoint.h"
#include "lardataobj/RecoBase/Vertex.h"
// Simulation...
#include "lardataobj/Simulation/SimEnergyDeposit.h"
// MC...
#include "nusimdata/SimulationBase/MCParticle.h"
#include "nusimdata/SimulationBase/MCTruth.h"

// Local Includes
#include "base_helper.h"
#include "geometry.h"
#include "hits.h"
#include "particle.h"
#include "server.h"
#include "utils.h"

namespace HepEVD {

// LArSoft requires a lot more use of various objects for
// converting things, so it is sometimes easier to keep
// a pointer to them, to ease passing around functions.
inline geo::WireReadoutGeom const *hepEvdLArSoftWireReadout = nullptr;

using RecoHitMap = std::map<const art::Ptr<recob::Hit>, std::string>;
inline RecoHitMap recoHitToEvdHit;

using SpacePointHitMap = std::map<const art::Ptr<recob::SpacePoint>, std::string>;
inline SpacePointHitMap spacePointToEvdHit;

// Get the current hit maps, such that properties and more can be added
// to the HepEVD hits via HepEVDServer::getHitById.
static RecoHitMap *getHitMap() { return &recoHitToEvdHit; }
static SpacePointHitMap *getSpacePointMap() { return &spacePointToEvdHit; }

// Set the HepEVD geometry by pulling the relevant information from the
// Pandora GeometryManager.
// Also register the map to the manager, so we don't leak memory.
static void setHepEVDGeometry() {

    if (isServerInitialised(true))
        return;

    // Store for later use.
    // For example, for most recob::Hit use cases, we need to convert
    // the wire position to a real position, using the geometry.
    geo::WireReadoutGeom const &wireReadout = art::ServiceHandle<geo::WireReadout>()->Get();
    hepEvdLArSoftWireReadout = &wireReadout;

    // Get the geometry service, to pull out all the relevant information.
    art::ServiceHandle<geo::Geometry const> geometry;

    Volumes volumes;

    for (const auto &cryostat : geometry->Iterate<geo::CryostatGeo>()) {
        for (const auto &tpc1 : geometry->Iterate<geo::TPCGeo>(cryostat.ID())) {

            const auto tpc1Bounds = tpc1.ActiveBoundingBox();
            float driftMinX(tpc1Bounds.MinX()), driftMaxX(tpc1Bounds.MaxX());
            float driftMinY(tpc1Bounds.MinY()), driftMaxY(tpc1Bounds.MaxY());
            float driftMinZ(tpc1Bounds.MinZ()), driftMaxZ(tpc1Bounds.MaxZ());

            const double min1((0.5 * (driftMinX + driftMaxX)) - 0.25 * std::fabs(driftMaxX - driftMinX));
            const double max1((0.5 * (driftMinX + driftMaxX)) + 0.25 * std::fabs(driftMaxX - driftMinX));

            for (const auto &tpc2 : geometry->Iterate<geo::TPCGeo>(cryostat.ID())) {

                if (tpc1.DriftDir() != tpc2.DriftDir())
                    continue;

                const auto tpc2Bounds = tpc2.ActiveBoundingBox();
                const float driftMinX2(tpc2Bounds.MinX()), driftMaxX2(tpc2Bounds.MaxX());
                const float driftMinY2(tpc2Bounds.MinY()), driftMaxY2(tpc2Bounds.MaxY());
                const float driftMinZ2(tpc2Bounds.MinZ()), driftMaxZ2(tpc2Bounds.MaxZ());

                const double min2((0.5 * (driftMinX2 + driftMaxX2)) - 0.25 * std::fabs(driftMaxX2 - driftMinX2));
                const double max2((0.5 * (driftMinX2 + driftMaxX2)) + 0.25 * std::fabs(driftMaxX2 - driftMinX2));

                if ((min2 > max1) || (min1 > max2))
                    continue;

                driftMinX = std::min(driftMinX, driftMinX2);
                driftMaxX = std::max(driftMaxX, driftMaxX2);
                driftMinY = std::min(driftMinY, driftMinY2);
                driftMaxY = std::max(driftMaxY, driftMaxY2);
                driftMinZ = std::min(driftMinZ, driftMinZ2);
                driftMaxZ = std::max(driftMaxZ, driftMaxZ2);
            }

            BoxVolume driftVolume(
                {0.5f * (driftMinX + driftMaxX), 0.5f * (driftMinY + driftMaxY), 0.5f * (driftMinZ + driftMaxZ)},
                (driftMaxX - driftMinX), (driftMaxY - driftMinY), (driftMaxZ - driftMinZ));

            // Every TPC in a merged group produces the same drift volume, so only keep one copy.
            const bool isDuplicate = std::any_of(volumes.begin(), volumes.end(), [&](const AllVolumes &existing) {
                const auto *box = std::get_if<BoxVolume>(&existing);
                return box && box->getCenter() == driftVolume.getCenter() &&
                       box->getXWidth() == driftVolume.getXWidth() && box->getYWidth() == driftVolume.getYWidth() &&
                       box->getZWidth() == driftVolume.getZWidth();
            });

            if (!isDuplicate)
                volumes.push_back(driftVolume);
        }
    }

    hepEVDLog("Adding " + std::to_string(volumes.size()) + " volumes to the geometry.");

    // Register the clear functions for the hit maps, so we can clear them when
    // we need to. Only once, as the server may be re-created after a full reset.
    if (createServer(DetectorGeometry(volumes))) {
        HepEVD::registerClearFunction([]() { recoHitToEvdHit.clear(); });
        HepEVD::registerClearFunction([]() { spacePointToEvdHit.clear(); });
    }
}

// Helper function to convert a geo::View_t to a HepEVD Hit Dimension.
static HitDimension getHepEVDHitDimension(geo::View_t geoHitType) {
    switch (geoHitType) {
    case geo::kU:
    case geo::kV:
    case geo::kW:
        return HitDimension::TWO_D;
    case geo::k3D:
        return HitDimension::THREE_D;
    default:
        // Default to 3D.
        // 2D hits have some special handling in HepEVD, so we don't want to
        // accidentally add them as 2D and get weird behaviour.
        return HitDimension::THREE_D;
    }
}

// Helper function to convert a geo::View_t to a HepEVD Hit Type.
static HitType getHepEVDHitType(geo::View_t geoHitType) {
    switch (geoHitType) {
    case geo::kU:
        return HitType::TWO_D_U;
    case geo::kV:
        return HitType::TWO_D_V;
    case geo::kW:
        return HitType::TWO_D_W;
    default:
        return HitType::GENERAL;
    }
}

static Hit getHitFromRecobHit(const art::Ptr<recob::Hit> &hit, const detinfo::DetectorPropertiesData &detProps) {
    const auto wireId(hit->WireID());
    const auto view(hit->View());

    const float x(detProps.ConvertTicksToX(hit->PeakTime(), wireId.Plane, wireId.TPC, wireId.Cryostat));
    const float e(hit->Integral());

    // Figure out the hits secondary coordinate.
    const auto wirePos(hepEvdLArSoftWireReadout->WirePtr(wireId)->GetCenter());
    const float theta(0.5f * M_PI - hepEvdLArSoftWireReadout->WireAngleToVertical(view, wireId));
    const float z(wirePos.Z() * cos(theta) - wirePos.Y() * sin(theta));

    // Now we can make a HepEVD hit.
    Hit hepEvdHit(Position({x, 0.0, z}), e);
    hepEvdHit.setDim(getHepEVDHitDimension(view));
    hepEvdHit.setHitType(getHepEVDHitType(view));

    return hepEvdHit;
}

static void addRecoHits(const art::Event &evt, const std::string hitLabel, const std::string label = "") {

    if (!isServerInitialised())
        return;

    // Get the hit and detector property info.
    auto const detProps = art::ServiceHandle<detinfo::DetectorPropertiesService const>()->DataFor(evt);

    art::Handle<std::vector<recob::Hit>> hitHandle;
    std::vector<art::Ptr<recob::Hit>> hitVector;

    if (!evt.getByLabel(hitLabel, hitHandle)) {
        hepEVDLog("Failed to get recob::Hit data product.");
        throw cet::exception("HepEVD") << "Failed to get recob::Hit data product." << std::endl;
    }
    art::fill_ptr_vector(hitVector, hitHandle);

    Hits hits;

    for (const auto &hit : hitVector) {
        auto hepEvdHit(getHitFromRecobHit(hit, detProps));

        if (!label.empty())
            hepEvdHit.setLabel(label);

        recoHitToEvdHit[hit] = hepEvdHit.getId();
        hits.push_back(hepEvdHit);
    }

    hepEVDLog("Adding " + std::to_string(hits.size()) + " hits to the HepEVD server.");
    hepEVDServer->addHits(hits);
}

static void showMCParticles(const art::Event &evt, const std::string hitLabel, const std::string backTrackerLabel) {

    if (!isServerInitialised())
        return;

    // Get the hit and detector property info.
    auto const detProps = art::ServiceHandle<detinfo::DetectorPropertiesService const>()->DataFor(evt);

    art::Handle<std::vector<recob::Hit>> hitHandle;
    std::vector<art::Ptr<recob::Hit>> hitVector;

    if (!evt.getByLabel(hitLabel, hitHandle)) {
        if (hepEVDVerboseLogging)
            std::cout << "HepEVD: Failed to get recob::Hit data product." << std::endl;
        throw cet::exception("HepEVD") << "Failed to get recob::Hit data product." << std::endl;
    }
    art::fill_ptr_vector(hitVector, hitHandle);

    // Get backtracker info
    const auto assocMCPart(
        art::FindManyP<simb::MCParticle, anab::BackTrackerHitMatchingData>(hitHandle, evt, backTrackerLabel));

    MCHits mcHits;

    // Truth match
    for (unsigned int hitIndex = 0; hitIndex < hitVector.size(); hitIndex++) {
        const art::Ptr<recob::Hit> &hit(hitVector[hitIndex]);
        const std::vector<art::Ptr<simb::MCParticle>> &matchedMCParticles(assocMCPart.at(hit.key()));
        auto matchedDatas(assocMCPart.data(hit.key()));

        for (unsigned int mcParticleIndex = 0; mcParticleIndex < matchedMCParticles.size(); ++mcParticleIndex) {
            auto matchedData(matchedDatas.at(mcParticleIndex));
            if (!matchedData->isMaxIDE)
                continue;
            const art::Ptr<simb::MCParticle> &mcParticle(matchedMCParticles.at(mcParticleIndex));

            const auto hepEvdHit(getHitFromRecobHit(hit, detProps));
            MCHit mcHit(hepEvdHit.getPosition(), mcParticle->PdgCode(), hepEvdHit.getEnergy());
            mcHit.setDim(hepEvdHit.getDim());
            mcHit.setHitType(hepEvdHit.getHitType());
            mcHits.push_back(mcHit);
        }
    }

    hepEVDLog("Adding " + std::to_string(mcHits.size()) + " MC hits to the HepEVD server.");
    hepEVDServer->addMCHits(mcHits);
}

static void showMCTruth(const art::Event &evt, const std::string mcTruthLabel) {

    if (!isServerInitialised())
        return;

    art::Handle<std::vector<simb::MCTruth>> mcTruthHandle;
    std::vector<art::Ptr<simb::MCTruth>> mcTruthVector;

    if (!evt.getByLabel(mcTruthLabel, mcTruthHandle)) {
        if (hepEVDVerboseLogging)
            std::cout << "HepEVD: Failed to get simb::MCTruth data product." << std::endl;
        throw cet::exception("HepEVD") << "Failed to get simb::MCTruth data product." << std::endl;
    }
    art::fill_ptr_vector(mcTruthVector, mcTruthHandle);

    if (mcTruthVector.empty()) {
        hepEVDLog("No simb::MCTruth in the event, not setting the MC truth string.");
        return;
    }

    // Now, we can build up a string to show the interaction as a string:
    //   - \nu_e (3.1 GeV) -> e- (0.51 GeV) + p ...
    std::string incomingParticles;
    std::string outgoingParticles;

    // TODO: Double check this...really we just want the direct result
    //       of the Nu interaction, not everything.
    for (unsigned int i = 0; i < mcTruthVector[0]->NParticles(); ++i) {
        const auto particle(mcTruthVector[0]->GetParticle(i));
        std::string pdgString;

        if (!pdgIsVisible(particle.PdgCode()))
            continue;
        else if (particle.P() > 0.05)
            pdgString = pdgToString(particle.PdgCode(), particle.P());
        else
            pdgString = pdgToString(particle.PdgCode());

        if (particle.StatusCode() == 0) {
            if (!incomingParticles.empty())
                incomingParticles += " + ";
            incomingParticles += pdgString;
        } else if (particle.StatusCode() == 1) {
            if (!outgoingParticles.empty())
                outgoingParticles += " + ";
            outgoingParticles += pdgString;
        }
    }

    const std::string mcTruthString(incomingParticles + " \\rightarrow " + outgoingParticles);

    hepEVDLog("Set MC truth to " + mcTruthString);
    hepEVDServer->setMCTruth(mcTruthString);
}

static Particle addParticle(const art::Ptr<recob::PFParticle> &pfp,
                            const std::vector<art::Ptr<recob::SpacePoint>> &spacePoints,
                            const std::vector<art::Ptr<recob::Cluster>> &clusters,
                            const std::vector<art::Ptr<recob::Vertex>> &vertices,
                            const art::FindManyP<recob::Hit> &clusterHitAssoc,
                            const detinfo::DetectorPropertiesData &detProps, const std::string label = "") {

    Hits hits;

    // Add the 2D Hits first, which we need to get to via the clusters...
    for (const auto &cluster : clusters) {

        std::vector<art::Ptr<recob::Hit>> clusterHits(clusterHitAssoc.at(cluster.key()));

        for (const auto &hit : clusterHits) {
            auto hepEvdHit(getHitFromRecobHit(hit, detProps));

            if (!label.empty())
                hepEvdHit.setLabel(label);

            recoHitToEvdHit[hit] = hepEvdHit.getId();
            hits.push_back(hepEvdHit);
        }
    }

    // Next, add the 3D hits...
    for (const auto &spacePoint : spacePoints) {

        const auto pos(spacePoint->XYZ());
        const float x(pos[0]);
        const float y(pos[1]);
        const float z(pos[2]);

        Hit hepEvdHit(Position({x, y, z}), 0.f);
        hepEvdHit.setDim(HitDimension::THREE_D);

        if (!label.empty())
            hepEvdHit.setLabel(label);

        spacePointToEvdHit[spacePoint] = hepEvdHit.getId();
        hits.push_back(hepEvdHit);
    }

    std::string id(getUUID());
    Particle particle(hits, id, pfp->PdgCode() == 13 ? "Track-like" : "Shower-like");

    // Set the interaction type, based on the parent PFP.
    const auto pdgCode(std::abs(pfp->PdgCode()));
    const auto isNeutrino(pfp->IsPrimary() && (pdgCode == 12 || pdgCode == 14 || pdgCode == 16));
    particle.setPrimary(pfp->IsPrimary());

    if (isNeutrino)
        particle.setInteractionType(InteractionType::NEUTRINO);
    else
        particle.setInteractionType(InteractionType::COSMIC);

    Markers vertexMarkers;

    for (const auto &vertex : vertices) {
        const auto pos(vertex->position());
        const float x(pos.X());
        const float y(pos.Y());
        const float z(pos.Z());

        Point recoVertex({x, y, z});

        if (!isNeutrino)
            recoVertex.setColour("yellow");

        vertexMarkers.push_back(recoVertex);

        // TODO: 2D vertex markers.
    }

    particle.setVertices(vertexMarkers);

    return particle;
}

static void addPFPs(const art::Event &evt, const std::string pfpModuleLabel, const std::string label = "") {

    if (!isServerInitialised())
        return;

    // Get the hit and detector property info.
    // TODO: Consider adding a setup command, maybe one the builds on top of isServerInitialised.
    // It could setup some of these global variables and quit out if not available.
    auto const detProps = art::ServiceHandle<detinfo::DetectorPropertiesService const>()->DataFor(evt);

    Particles particles;
    std::map<const art::Ptr<recob::PFParticle>, size_t> pfpToParticleMap;

    art::Handle<std::vector<recob::PFParticle>> pfpHandle;
    std::vector<art::Ptr<recob::PFParticle>> particleVector;

    if (!evt.getByLabel(pfpModuleLabel, pfpHandle)) {
        if (hepEVDVerboseLogging)
            std::cout << "HepEVD: Failed to get recob::PFParticle data product." << std::endl;
        throw cet::exception("HepEVD") << "Failed to get recob::PFParticle data product." << std::endl;
    }
    art::fill_ptr_vector(particleVector, pfpHandle);

    // Also need the cluster information, to go via it to get the recob::Hit info.
    art::Handle<std::vector<recob::Cluster>> clusterHandle;

    if (!evt.getByLabel(pfpModuleLabel, clusterHandle)) {
        if (hepEVDVerboseLogging)
            std::cout << "HepEVD: Failed to get recob::Cluster data product." << std::endl;
        throw cet::exception("HepEVD") << "Failed to get recob::Cluster data product." << std::endl;
    }

    const auto pfpClusterAssoc(art::FindManyP<recob::Cluster>(pfpHandle, evt, pfpModuleLabel));
    const auto clusterHitAssoc(art::FindManyP<recob::Hit>(clusterHandle, evt, pfpModuleLabel));
    const auto spacePointAssoc(art::FindManyP<recob::SpacePoint>(pfpHandle, evt, pfpModuleLabel));
    const auto vertexAssoc(art::FindManyP<recob::Vertex>(pfpHandle, evt, pfpModuleLabel));

    // First, build up some useful information about the particles, and then we can
    // go through and add the particles, and then add the parent/child relationships.
    std::map<int, art::Ptr<recob::PFParticle>> pfpMap;
    std::map<int, int> childToParentMap;

    // Link every PFP to its ID and its parent PFP.
    // We can then use that when we traverse the parent/child relationships.
    for (const auto &pfp : particleVector) {
        pfpMap.insert({pfp->Self(), pfp});
        childToParentMap.insert({pfp->Self(), pfp->Parent()});
    }

    // Now, with all that information, we can go through and add the particles.
    for (const auto &pfp : particleVector) {

        // Grab all the required bits...
        const std::vector<art::Ptr<recob::SpacePoint>> &pfpSpacePoints(spacePointAssoc.at(pfp.key()));
        const std::vector<art::Ptr<recob::Cluster>> &clusters(pfpClusterAssoc.at(pfp.key()));
        const std::vector<art::Ptr<recob::Vertex>> &vertices(vertexAssoc.at(pfp.key()));

        const auto particle = addParticle(pfp, pfpSpacePoints, clusters, vertices, clusterHitAssoc, detProps, label);
        particles.push_back(particle);
        pfpToParticleMap.insert({pfp, particles.size() - 1});
    }

    // Finally, link up the parent/child relationships.
    for (const auto &childToParentPair : childToParentMap) {

        if (childToParentPair.first == childToParentPair.second) {
            continue;
        }

        // Skip anything without a parent in this collection. This covers
        // primary particles (whose parent is kPFParticlePrimary), as well as
        // any parent that is missing from the collection.
        const auto childIt(pfpMap.find(childToParentPair.first));
        const auto parentIt(pfpMap.find(childToParentPair.second));

        if (childIt == pfpMap.end() || parentIt == pfpMap.end() || childIt->second->IsPrimary())
            continue;

        const auto childParticleIndex(pfpToParticleMap.at(childIt->second));
        const auto parentParticleIndex(pfpToParticleMap.at(parentIt->second));

        particles[parentParticleIndex].addChild(particles[childParticleIndex].getID());
        particles[childParticleIndex].setParentID(particles[parentParticleIndex].getID());
    }

    hepEVDLog("Adding " + std::to_string(particles.size()) + " particles to the HepEVD server.");
    hepEVDServer->addParticles(particles);
}

}; // namespace HepEVD

#endif // HEP_EVD_LARSOFT_HELPERS_H
