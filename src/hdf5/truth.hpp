#pragma once

// Reading the MC truth: which true particles made each hit, and the true
// particles and neutrino interactions of the simulated spill.

#include <cstdint>
#include <unordered_map>
#include <vector>

#include <highfive/H5File.hpp>

#include "hdf5/readers.hpp"
#include "hdf5/schema.hpp"
#include "ndlar/hdf5/paths.hpp"
#include "ndlar/hdf5/types.hpp"

namespace ndlar::hdf5
{

class TruthReader
{
public:
    // Adds everything needed to read the truth to the list of missing datasets.
    static void check(MissingDatasets &missing, const paths::Layout &layout);

    TruthReader(const HighFive::File &file, const paths::Layout &layout, paths::HitType hit_type);

    // Fills in the spill ID, the truth of each hit, and the true particles and
    // interactions of the spill. `hit_rows` are the rows of `hits` in the hit
    // table. If the spill can't be found, the spill ID is left as -1 and
    // nothing else is filled.
    void read(size_t event_index, const std::vector<uint32_t> &hit_rows, const std::vector<CaloHit> &hits, EventProducts &out) const;

private:
    // The spill of an event, found by following hits -> packets -> true segments.
    std::optional<int64_t> find_spill_id(const std::vector<uint32_t> &prompt_hits) const;

    // Fill in which true segments contributed to each hit.
    void add_hit_truth(const std::vector<CaloHit> &hits, EventProducts &out) const;

    paths::HitType hit_type_;

    BacktrackTable backtrack_;
    Table<TrueSegment> segments_;
    Table<Trajectory> trajectories_;
    Table<Interaction> interactions_;

    LinkReader hit_to_backtrack_;
    LinkReader event_to_prompt_hits_;
    LinkReader prompt_hit_to_packet_;
    LinkReader packet_to_segment_;

    // Which rows of each table belong to each spill.
    std::unordered_map<int64_t, std::vector<size_t>> segment_rows_;
    std::unordered_map<int64_t, std::vector<size_t>> trajectory_rows_;
    std::unordered_map<int64_t, std::vector<size_t>> interaction_rows_;
};

} // namespace ndlar::hdf5
