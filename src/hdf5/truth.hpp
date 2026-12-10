#pragma once

// Converting rows of the MC truth tables into the output format.

#include <vector>

#include "hdf5/schema.hpp"
#include "ndlar/common.hpp"
#include "ndlar/hdf5/types.hpp"

namespace ndlar::hdf5
{

// Convert interaction flags into the mode encoding expected by output consumers.
inline int32_t interaction_mode(const Interaction &interaction)
{
    // Order matters: later flags take priority.
    int32_t mode = 1000;
    if (interaction.isQES)
        mode = 0;
    if (interaction.isRES)
        mode = 1;
    if (interaction.isDIS)
        mode = 2;
    if (interaction.isCOH)
        mode = 3;
    if (interaction.isCOH && interaction.isQES)
        mode = 4;
    if (interaction.isMEC)
        mode = 10;
    return mode;
}

inline void append_trajectories(const std::vector<Trajectory> &rows, EventProducts &out)
{
    for (const Trajectory &row : rows)
    {
        out.mcp_startx.push_back(row.xyz_start[0]);
        out.mcp_starty.push_back(row.xyz_start[1]);
        out.mcp_startz.push_back(row.xyz_start[2]);
        out.mcp_endx.push_back(row.xyz_end[0]);
        out.mcp_endy.push_back(row.xyz_end[1]);
        out.mcp_endz.push_back(row.xyz_end[2]);
        out.mcp_id.push_back(row.file_traj_id);
        out.mcp_idLocal.push_back(row.traj_id);
        out.mcp_pdg.push_back(row.pdg_id);
        out.mcp_energy.push_back(row.E_start * ndlar::kMeVToGeV);
        out.mcp_px.push_back(row.pxyz_start[0] * ndlar::kMeVToGeV);
        out.mcp_py.push_back(row.pxyz_start[1] * ndlar::kMeVToGeV);
        out.mcp_pz.push_back(row.pxyz_start[2] * ndlar::kMeVToGeV);
        out.mcp_nuid.push_back(static_cast<int64_t>(row.vertex_id));
        out.mcp_mother.push_back(row.parent_id);
    }
}

inline void append_interactions(const std::vector<Interaction> &rows, EventProducts &out)
{
    for (const Interaction &row : rows)
    {
        out.nuID.push_back(static_cast<int64_t>(row.vertex_id));
        out.nue.push_back(row.Enu * ndlar::kMeVToGeV);
        out.nuPDG.push_back(row.nu_pdg);
        out.nupx.push_back(row.nu_4mom[0] * ndlar::kMeVToGeV);
        out.nupy.push_back(row.nu_4mom[1] * ndlar::kMeVToGeV);
        out.nupz.push_back(row.nu_4mom[2] * ndlar::kMeVToGeV);
        out.nuvtxx.push_back(row.x_vert);
        out.nuvtxy.push_back(row.y_vert);
        out.nuvtxz.push_back(row.z_vert);
        out.ccnc.push_back(row.isCC ? 0 : 1);
        out.mode.push_back(interaction_mode(row));
    }
}

} // namespace ndlar::hdf5
