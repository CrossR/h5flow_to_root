#include "hdf5/truth.hpp"

#include <algorithm>

#include "ndlar/common.hpp"

namespace ndlar::hdf5
{

namespace
{

// Convert interaction flags into the mode encoding expected by output consumers.
int32_t interaction_mode(const Interaction &interaction)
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

void append_trajectories(const std::vector<Trajectory> &rows, EventProducts &out)
{
    for (const Trajectory &row : rows)
    {
        out.particles.startx.push_back(row.xyz_start[0]);
        out.particles.starty.push_back(row.xyz_start[1]);
        out.particles.startz.push_back(row.xyz_start[2]);
        out.particles.endx.push_back(row.xyz_end[0]);
        out.particles.endy.push_back(row.xyz_end[1]);
        out.particles.endz.push_back(row.xyz_end[2]);
        out.particles.id.push_back(row.file_traj_id);
        out.particles.idLocal.push_back(row.traj_id);
        out.particles.pdg.push_back(row.pdg_id);
        out.particles.energy.push_back(row.E_start * ndlar::kMeVToGeV);
        out.particles.px.push_back(row.pxyz_start[0] * ndlar::kMeVToGeV);
        out.particles.py.push_back(row.pxyz_start[1] * ndlar::kMeVToGeV);
        out.particles.pz.push_back(row.pxyz_start[2] * ndlar::kMeVToGeV);
        out.particles.nuid.push_back(static_cast<int64_t>(row.vertex_id));
        out.particles.mother.push_back(row.parent_id);
    }
}

void append_interactions(const std::vector<Interaction> &rows, EventProducts &out)
{
    for (const Interaction &row : rows)
    {
        out.interactions.id.push_back(static_cast<int64_t>(row.vertex_id));
        out.interactions.energy.push_back(row.Enu * ndlar::kMeVToGeV);
        out.interactions.pdg.push_back(row.nu_pdg);
        out.interactions.px.push_back(row.nu_4mom[0] * ndlar::kMeVToGeV);
        out.interactions.py.push_back(row.nu_4mom[1] * ndlar::kMeVToGeV);
        out.interactions.pz.push_back(row.nu_4mom[2] * ndlar::kMeVToGeV);
        out.interactions.vtxx.push_back(row.x_vert);
        out.interactions.vtxy.push_back(row.y_vert);
        out.interactions.vtxz.push_back(row.z_vert);
        out.interactions.ccnc.push_back(row.isCC ? 0 : 1);
        out.interactions.mode.push_back(interaction_mode(row));
    }
}

// Read all rows of a table belonging to one spill.
template <typename Row>
std::vector<Row> read_spill(const Table<Row> &table, const std::unordered_map<int64_t, std::vector<size_t>> &index, int64_t spill_id)
{
    const auto rows = index.find(spill_id);
    return rows == index.end() ? std::vector<Row>{} : table.read_rows(rows->second);
}

} // namespace

void TruthReader::check(MissingDatasets &missing, const paths::Layout &layout)
{
    missing.need_table(layout.backtrack);
    missing.need_table(paths::kSegments);
    missing.need_table(paths::kTrajectories);
    missing.need_table(paths::kInteractions);
    missing.need_link(layout.hit_to_backtrack);
    missing.need_link(layout.event_to_prompt_hits);
    missing.need_link(layout.prompt_hit_to_packet);
    missing.need_link(layout.packet_to_segment);
}

TruthReader::TruthReader(const HighFive::File &file, const paths::Layout &layout, paths::HitType hit_type) :
    hit_type_(hit_type),
    backtrack_(file, layout.backtrack),
    segments_(file, paths::kSegments),
    trajectories_(file, paths::kTrajectories),
    interactions_(file, paths::kInteractions),
    hit_to_backtrack_(file, layout.hit_to_backtrack),
    event_to_prompt_hits_(file, layout.event_to_prompt_hits),
    prompt_hit_to_packet_(file, layout.prompt_hit_to_packet),
    packet_to_segment_(file, layout.packet_to_segment),
    segment_rows_(segments_.rows_by_event()),
    trajectory_rows_(trajectories_.rows_by_event()),
    interaction_rows_(interactions_.rows_by_event())
{
}

std::optional<int64_t> TruthReader::find_spill_id(const std::vector<uint32_t> &prompt_hits) const
{
    const LinkedRows packets_of_hit = prompt_hit_to_packet_.load(prompt_hits);

    std::vector<uint32_t> packets;
    for (const uint32_t hit : prompt_hits)
        packets_of_hit.for_each(hit,
            [&](uint32_t packet)
            {
                packets.push_back(packet);
                return true;
            });

    const LinkedRows segments_of_packet = packet_to_segment_.load(packets);

    for (const uint32_t packet : packets)
    {
        if (const auto segment = segments_of_packet.first(packet))
        {
            const auto rows = segments_.read(*segment, 1);
            if (!rows.empty())
                return rows.front().event_id;
        }
    }

    return std::nullopt;
}

void TruthReader::add_hit_truth(const std::vector<CaloHit> &hits, EventProducts &out) const
{
    std::unordered_map<uint32_t, TrueSegment> segments_by_id;
    for (const TrueSegment &segment : read_spill(segments_, segment_rows_, out.info.spill_id))
        segments_by_id.emplace(segment.segment_id, segment);

    std::vector<uint32_t> hit_ids;
    hit_ids.reserve(hits.size());
    for (const CaloHit &hit : hits)
        hit_ids.push_back(hit.id);

    const LinkedRows backtrack_of_hit = hit_to_backtrack_.load(hit_ids);

    // Find which backtrack rows are needed, then read them all in one go.
    std::vector<std::optional<uint32_t>> backtrack_row(hits.size());
    std::vector<uint32_t> needed;
    for (size_t i = 0; i < hits.size(); ++i)
    {
        backtrack_row[i] = backtrack_of_hit.first(hit_ids[i]);
        if (backtrack_row[i] && *backtrack_row[i] < backtrack_.size())
            needed.push_back(*backtrack_row[i]);
    }
    std::sort(needed.begin(), needed.end());
    needed.erase(std::unique(needed.begin(), needed.end()), needed.end());
    const std::vector<std::vector<Contribution>> backtracks = backtrack_.read_rows(needed);

    for (size_t i = 0; i < hits.size(); ++i)
    {
        if (!backtrack_row[i])
            continue;

        const auto position = std::lower_bound(needed.begin(), needed.end(), *backtrack_row[i]);
        if (position == needed.end() || *position != *backtrack_row[i])
            continue;

        for (const Contribution &contribution : backtracks[position - needed.begin()])
        {
            // If the segment isn't in this spill, keep the fraction with zeroed
            // truth, so that all the vectors for a hit stay the same length.
            TrueSegment segment{};
            const auto found = segments_by_id.find(static_cast<uint32_t>(contribution.segment_id));
            if (found != segments_by_id.end())
                segment = found->second;

            out.hit_truth.packetFrac[i].push_back(static_cast<float>(contribution.fraction));
            out.hit_truth.pdg[i].push_back(segment.pdg_id);
            out.hit_truth.segmentID[i].push_back(segment.segment_id);
            out.hit_truth.particleID[i].push_back(segment.file_traj_id);
            out.hit_truth.particleIDLocal[i].push_back(segment.traj_id);
            out.hit_truth.vertexID[i].push_back(static_cast<int64_t>(segment.vertex_id));
        }
    }
}

void TruthReader::read(size_t event_index, const std::vector<uint32_t> &hit_rows, const std::vector<CaloHit> &hits, EventProducts &out) const
{
    // Every hit gets an entry, even if it ends up empty.
    out.hit_truth.resize(hits.size());

    // Events with fewer than two hits are given no truth, matching the original
    // Python conversion.
    if (hits.size() < 2)
        return;

    std::vector<uint32_t> prompt_hits;
    if (hit_type_ == paths::HitType::Prompt)
        prompt_hits = hit_rows;
    else
        prompt_hits = event_to_prompt_hits_.load(event_index, event_index).all(event_index);

    const std::optional<int64_t> spill_id = find_spill_id(prompt_hits);
    if (!spill_id)
        return;
    out.info.spill_id = *spill_id;

    add_hit_truth(hits, out);
    append_trajectories(read_spill(trajectories_, trajectory_rows_, out.info.spill_id), out);
    append_interactions(read_spill(interactions_, interaction_rows_, out.info.spill_id), out);
}

} // namespace ndlar::hdf5
