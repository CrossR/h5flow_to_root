#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "ndlar/common.hpp"

namespace ndlar::hdf5
{

// Everything read for one event. The names mostly match the branches of the
// output ROOT tree. Energies and momenta are in GeV, positions in cm.
struct EventProducts
{
    // Event info
    int32_t event_id = 0;
    int32_t trigger_id = ndlar::kInvalidTrigger;
    // Simulated spill this event came from, or -1 if unknown (always -1 for data).
    int64_t spill_id = -1;
    int32_t event_start_t = ndlar::kUnknownTime;
    int32_t event_end_t = ndlar::kUnknownTime;
    int32_t unix_ts = ndlar::kUnknownTime;
    int32_t unix_ts_usec = ndlar::kUnknownTime;

    // Hits: one entry per hit.
    std::vector<float> hit_x;
    std::vector<float> hit_y;
    std::vector<float> hit_z;
    std::vector<float> hit_charge;
    std::vector<float> hit_E;
    std::vector<float> hit_ts;
    std::vector<uint8_t> hit_io_group;
    std::vector<uint8_t> hit_io_channel;
    std::vector<uint8_t> hit_chip_id;
    std::vector<uint8_t> hit_channel_id;

    // Hit truth (MC only): one entry per hit, each holding one value per true
    // segment that contributed to that hit.
    std::vector<std::vector<float>> hit_packetFrac;
    std::vector<std::vector<int32_t>> hit_pdg;
    std::vector<std::vector<int64_t>> hit_segmentID;
    std::vector<std::vector<int64_t>> hit_particleID;
    std::vector<std::vector<int64_t>> hit_particleIDLocal;
    std::vector<std::vector<int64_t>> hit_vertexID;

    // True particles (MC only): one entry per particle in the spill.
    std::vector<float> mcp_startx;
    std::vector<float> mcp_starty;
    std::vector<float> mcp_startz;
    std::vector<float> mcp_endx;
    std::vector<float> mcp_endy;
    std::vector<float> mcp_endz;
    std::vector<int64_t> mcp_id;
    std::vector<int64_t> mcp_idLocal;
    std::vector<int32_t> mcp_pdg;
    std::vector<float> mcp_energy;
    std::vector<float> mcp_px;
    std::vector<float> mcp_py;
    std::vector<float> mcp_pz;
    std::vector<int64_t> mcp_nuid;
    std::vector<int64_t> mcp_mother;

    // True neutrino interactions (MC only): one entry per interaction in the spill.
    std::vector<int64_t> nuID;
    std::vector<float> nue;
    std::vector<int32_t> nuPDG;
    std::vector<float> nupx;
    std::vector<float> nupy;
    std::vector<float> nupz;
    std::vector<float> nuvtxx;
    std::vector<float> nuvtxy;
    std::vector<float> nuvtxz;
    std::vector<int32_t> ccnc;
    std::vector<int32_t> mode;
};

} // namespace ndlar::hdf5
