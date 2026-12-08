//
// Hit-based functions for the HepEVD Python Bindings
//

// Standard includes
#include <cmath>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <vector>

// Include the HepEVD header files.
#define HEP_EVD_BASE_HELPER 1
#include "hep_evd.h"

// Local Includes
#include "include/array_list_utils.hpp"
#include "include/global.hpp"
#include "include/hits.hpp"

// Include nanobind
#include <nanobind/nanobind.h>
#include <nanobind/ndarray.h>
#include <nanobind/stl/string.h>

namespace nb = nanobind;

namespace HepEVD_py {

// Convert a column value into an enum value, checking it is a valid one.
template <typename EnumType> EnumType toEnum(const double value, const int maxValue, const std::string &name) {
    if (value != std::floor(value) || value < 0 || value > maxValue)
        throw std::runtime_error("HepEVD: Invalid " + name + " value " + std::to_string(value) +
                                 ", must be one of the HepEVD." + name + " enum values");
    return static_cast<EnumType>(static_cast<int>(value));
}

template <typename T> T processHitRow(const double *rowData, bool includesDimensionAndView, const std::string &label) {
    int idx = 0;
    double x = rowData[idx++];
    double y = rowData[idx++];
    double z = rowData[idx++];
    double energy = rowData[idx++];

    T hit = [&]() {
        if constexpr (std::is_same_v<T, HepEVD::MCHit>) {
            const double pdgCode = rowData[idx++];
            return T(HepEVD::Position({x, y, z}), pdgCode, energy);
        } else {
            return T(HepEVD::Position({x, y, z}), energy);
        }
    }();

    if constexpr (!std::is_same_v<T, HepEVD::MCHit>)
        pythonHitMap[std::make_tuple(x, y, z, energy)] = hit.getId();

    if (includesDimensionAndView) {
        hit.setDim(toEnum<HepEVD::HitDimension>(rowData[idx++], HepEVD::TWO_D, "HitDimension"));
        hit.setHitType(toEnum<HepEVD::HitType>(rowData[idx++], HepEVD::TWO_D_W, "HitType"));
    }

    if (label != "")
        hit.setLabel(label);

    return hit;
}

template <typename T> std::vector<T> parse_hits(nb::handle hits, const std::string &label) {

    if (!isArrayOrList(hits))
        throw std::runtime_error("HepEVD: Hits must be an array or list");

    const DoubleTable table = getTable(hits);
    std::vector<T> hepEVDHits;

    if (table.rows == 0)
        return hepEVDHits;

    // (x, y, z, energy), plus the PDG for MC hits, then optionally (dimension, view).
    const size_t baseColumns = std::is_same_v<T, HepEVD::MCHit> ? 5 : 4;

    if (table.cols != baseColumns && table.cols != baseColumns + 2)
        throw std::runtime_error("HepEVD: Hits array must have " + std::to_string(baseColumns) + " or " +
                                 std::to_string(baseColumns + 2) + " columns, not " + std::to_string(table.cols));

    const bool includesDimensionAndView = table.cols == baseColumns + 2;

    hepEVDHits.reserve(table.rows);
    for (size_t i = 0; i < table.rows; i++)
        hepEVDHits.push_back(processHitRow<T>(table.row(i), includesDimensionAndView, label));

    return hepEVDHits;
}

template <typename T> void add_hits(nb::handle hits, std::string label) {

    if (!HepEVD::isServerInitialised())
        return;

    const std::vector<T> hepEVDHits = parse_hits<T>(hits, label);

    if constexpr (std::is_same_v<T, HepEVD::MCHit>) {
        HepEVD::hepEVDLog("Adding " + std::to_string(hepEVDHits.size()) + " MC hits to the HepEVD server.");
        HepEVD::getServer()->addMCHits(hepEVDHits);
    } else {
        HepEVD::hepEVDLog("Adding " + std::to_string(hepEVDHits.size()) + " hits to the HepEVD server.");
        HepEVD::getServer()->addHits(hepEVDHits);
    }
}

void set_hit_properties(nb::handle hit, nb::dict properties) {

    if (!HepEVD::isServerInitialised())
        return;

    if (!isArrayOrList(hit))
        throw std::runtime_error("HepEVD: Hit must be an array or list");

    BasicSizeInfo hitSize = getBasicSizeInfo(hit);

    if (hitSize.size() != 1)
        throw std::runtime_error("HepEVD: Hit array must be 1D");
    else if (hitSize[0] < 4)
        throw std::runtime_error("HepEVD: Hit array must have at least 4 columns (x, y, z, energy), not " +
                                 std::to_string(hitSize[0]));

    // Hits are looked up by (x, y, z, energy) only, so any extra columns
    // (dimension, view) are ignored.
    auto data = getItems(hit, 0, 4);
    RawHit inputHit = std::make_tuple(data[0], data[1], data[2], data[3]);

    const auto it = pythonHitMap.find(inputHit);
    if (it == pythonHitMap.end())
        throw std::runtime_error("HepEVD: No hit exists with the given position");

    HepEVD::Hit *hepEVDHit = HepEVD::getServer()->getHitById(it->second);

    if (!hepEVDHit)
        throw std::runtime_error("HepEVD: Hit no longer exists (was the server reset?)");

    for (auto item : properties) {
        std::string key = nb::cast<std::string>(item.first);
        double value = nb::cast<double>(item.second);

        hepEVDHit->addProperties({{key, value}});
    }
}

// Instantiate the templated functions.
template std::vector<HepEVD::Hit> parse_hits<HepEVD::Hit>(nb::handle hits, const std::string &label);
template std::vector<HepEVD::MCHit> parse_hits<HepEVD::MCHit>(nb::handle hits, const std::string &label);
template void add_hits<HepEVD::Hit>(nb::handle hits, std::string label);
template void add_hits<HepEVD::MCHit>(nb::handle hits, std::string label);

} // namespace HepEVD_py
