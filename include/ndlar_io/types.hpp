#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "ndlar_io/common.hpp"

namespace ndlar_io
{

// Event info.
struct EventInfo
{
    int32_t event_id = 0;
    int32_t trigger_id = ndlar_io::kInvalidTrigger;
    // Simulated spill this event came from, or -1 if unknown (always -1 for data).
    int64_t spill_id = -1;
    int32_t event_start_t = ndlar_io::kUnknownTime;
    int32_t event_end_t = ndlar_io::kUnknownTime;
    int32_t unix_ts = ndlar_io::kUnknownTime;
    int32_t unix_ts_usec = ndlar_io::kUnknownTime;
};

// Hits: one entry per hit.
struct Hits
{
    std::vector<float> x;
    std::vector<float> y;
    std::vector<float> z;
    std::vector<float> charge;
    std::vector<float> E;
    std::vector<float> ts;
    std::vector<uint8_t> io_group;
    std::vector<uint8_t> io_channel;
    std::vector<uint8_t> chip_id;
    std::vector<uint8_t> channel_id;

    size_t size() const
    {
        return x.size();
    }
};

// Hit truth (MC only): one entry per hit, each holding one value per true
// segment that contributed to that hit.
struct HitTruth
{
    std::vector<std::vector<float>> packetFrac;
    std::vector<std::vector<int32_t>> pdg;
    std::vector<std::vector<int64_t>> segmentID;
    std::vector<std::vector<int64_t>> particleID;
    std::vector<std::vector<int64_t>> particleIDLocal;
    std::vector<std::vector<int64_t>> vertexID;

    // Give each of n hits an empty entry.
    void resize(size_t n)
    {
        packetFrac.resize(n);
        pdg.resize(n);
        segmentID.resize(n);
        particleID.resize(n);
        particleIDLocal.resize(n);
        vertexID.resize(n);
    }
};

// True particles (MC only): one entry per particle in the spill.
struct Particles
{
    std::vector<float> startx;
    std::vector<float> starty;
    std::vector<float> startz;
    std::vector<float> endx;
    std::vector<float> endy;
    std::vector<float> endz;
    std::vector<int64_t> id;
    std::vector<int64_t> idLocal;
    std::vector<int32_t> pdg;
    std::vector<float> energy;
    std::vector<float> px;
    std::vector<float> py;
    std::vector<float> pz;
    std::vector<int64_t> nuid;
    std::vector<int64_t> mother;
};

// True neutrino interactions (MC only): one entry per interaction in the spill.
struct Interactions
{
    std::vector<int64_t> id;
    std::vector<float> energy;
    std::vector<int32_t> pdg;
    std::vector<float> px;
    std::vector<float> py;
    std::vector<float> pz;
    std::vector<float> vtxx;
    std::vector<float> vtxy;
    std::vector<float> vtxz;
    std::vector<int32_t> ccnc;
    std::vector<int32_t> mode;
};

// Everything read for one event. Energies and momenta are in GeV, positions in cm.
struct EventProducts
{
    EventInfo info;
    Hits hits;
    HitTruth hit_truth;
    Particles particles;
    Interactions interactions;
};

} // namespace ndlar_io
