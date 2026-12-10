#include "ndlar/interface.hpp"

#include <algorithm>
#include <climits>
#include <stdexcept>

#include <highfive/H5File.hpp>

#include "hdf5/readers.hpp"
#include "hdf5/truth.hpp"
#include "lzf_filter.h"

namespace ndlar::hdf5
{

namespace
{

// Open the file, after checking it has everything we are going to read, so that
// a problem is reported with the names of everything that is missing.
HighFive::File open_and_check(const std::string &filepath, const paths::Layout &layout, bool has_mc)
{
    // Needed to read LZF compressed files, such as 2x2 data.
    if (register_lzf() < 0)
        throw std::runtime_error("Failed to register the HDF5 LZF filter");

    HighFive::File file(filepath, HighFive::File::ReadOnly);
    std::string missing;

    const auto need_table = [&](const std::string &table)
    {
        if (!file.exist(paths::data(table)))
            missing += "\n  " + paths::data(table);
    };
    const auto need_link = [&](const paths::Link &link)
    {
        if (!LinkReader::exists(file, link))
            missing += "\n  " + link.regions() + " (and the matching ref dataset)";
    };

    need_table(paths::kEvents);
    need_table(layout.hits);
    need_link(layout.event_to_hits);

    if (has_mc)
    {
        need_table(layout.backtrack);
        need_table(paths::kSegments);
        need_table(paths::kTrajectories);
        need_table(paths::kInteractions);
        need_link(layout.hit_to_backtrack);
        need_link(layout.event_to_prompt_hits);
        need_link(layout.prompt_hit_to_packet);
        need_link(layout.packet_to_segment);
    }

    if (!missing.empty())
    {
        const std::string hint = has_mc ? "\nIf this is a data file, use --data." : "";
        throw std::runtime_error(filepath + " is missing:" + missing + hint);
    }

    return file;
}

// The tables and links only needed for MC.
struct TruthReaders
{
    TruthReaders(const HighFive::File &file, const paths::Layout &layout) :
        backtrack(file, layout.backtrack),
        segments(file, paths::kSegments),
        trajectories(file, paths::kTrajectories),
        interactions(file, paths::kInteractions),
        hit_to_backtrack(file, layout.hit_to_backtrack),
        event_to_prompt_hits(file, layout.event_to_prompt_hits),
        prompt_hit_to_packet(file, layout.prompt_hit_to_packet),
        packet_to_segment(file, layout.packet_to_segment),
        segment_rows(segments.rows_by_event()),
        trajectory_rows(trajectories.rows_by_event()),
        interaction_rows(interactions.rows_by_event())
    {
    }

    BacktrackTable backtrack;
    Table<TrueSegment> segments;
    Table<Trajectory> trajectories;
    Table<Interaction> interactions;

    LinkReader hit_to_backtrack;
    LinkReader event_to_prompt_hits;
    LinkReader prompt_hit_to_packet;
    LinkReader packet_to_segment;

    // Which rows of each table belong to each spill.
    std::unordered_map<int64_t, std::vector<size_t>> segment_rows;
    std::unordered_map<int64_t, std::vector<size_t>> trajectory_rows;
    std::unordered_map<int64_t, std::vector<size_t>> interaction_rows;
};

// Read all rows of a table belonging to one spill.
template <typename Row>
std::vector<Row> read_spill(const Table<Row> &table, const std::unordered_map<int64_t, std::vector<size_t>> &index, int64_t spill_id)
{
    const auto rows = index.find(spill_id);
    return rows == index.end() ? std::vector<Row>{} : table.read_rows(rows->second);
}

// An event's spill is found by following hits -> packets -> true segments, and
// taking the spill of the first segment found.
std::optional<int64_t> find_spill_id(const TruthReaders &truth, const std::vector<uint32_t> &prompt_hits)
{
    const LinkedRows packets_of_hit = truth.prompt_hit_to_packet.load(prompt_hits);

    std::vector<uint32_t> packets;
    for (const uint32_t hit : prompt_hits)
        packets_of_hit.for_each(hit,
            [&](uint32_t packet)
            {
                packets.push_back(packet);
                return true;
            });

    const LinkedRows segments_of_packet = truth.packet_to_segment.load(packets);

    for (const uint32_t packet : packets)
    {
        if (const auto segment = segments_of_packet.first(packet))
        {
            const auto rows = truth.segments.read(*segment, 1);
            if (!rows.empty())
                return rows.front().event_id;
        }
    }

    return std::nullopt;
}

// Fill in which true segments contributed to each hit.
void add_hit_truth(const TruthReaders &truth, const std::vector<CaloHit> &hits, EventProducts &out)
{
    std::unordered_map<uint32_t, TrueSegment> segments_by_id;
    for (const TrueSegment &segment : read_spill(truth.segments, truth.segment_rows, out.spill_id))
        segments_by_id.emplace(segment.segment_id, segment);

    std::vector<uint32_t> hit_ids;
    hit_ids.reserve(hits.size());
    for (const CaloHit &hit : hits)
        hit_ids.push_back(hit.id);

    const LinkedRows backtrack_of_hit = truth.hit_to_backtrack.load(hit_ids);

    // Find which backtrack rows are needed, then read them all in one go.
    std::vector<std::optional<uint32_t>> backtrack_row(hits.size());
    std::vector<uint32_t> needed;
    for (size_t i = 0; i < hits.size(); ++i)
    {
        backtrack_row[i] = backtrack_of_hit.first(hit_ids[i]);
        if (backtrack_row[i] && *backtrack_row[i] < truth.backtrack.size())
            needed.push_back(*backtrack_row[i]);
    }
    std::sort(needed.begin(), needed.end());
    needed.erase(std::unique(needed.begin(), needed.end()), needed.end());
    const std::vector<std::vector<Contribution>> backtracks = truth.backtrack.read_rows(needed);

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

            out.hit_packetFrac[i].push_back(static_cast<float>(contribution.fraction));
            out.hit_pdg[i].push_back(segment.pdg_id);
            out.hit_segmentID[i].push_back(segment.segment_id);
            out.hit_particleID[i].push_back(segment.file_traj_id);
            out.hit_particleIDLocal[i].push_back(segment.traj_id);
            out.hit_vertexID[i].push_back(static_cast<int64_t>(segment.vertex_id));
        }
    }
}

void add_hits(const std::vector<CaloHit> &hits, EventProducts &out)
{
    for (const CaloHit &hit : hits)
    {
        out.hit_x.push_back(hit.x);
        out.hit_y.push_back(hit.y);
        out.hit_z.push_back(hit.z);
        out.hit_charge.push_back(hit.Q);
        out.hit_E.push_back(hit.E);
        out.hit_ts.push_back(hit.ts_pps);
        out.hit_io_group.push_back(hit.io_group);
        out.hit_io_channel.push_back(hit.io_channel);
        out.hit_chip_id.push_back(hit.chip_id);
        out.hit_channel_id.push_back(hit.channel_id);
    }
}

} // namespace

struct HDF5EventProvider::Impl
{
    Impl(const std::string &filepath, paths::HitType type, bool has_mc) :
        hit_type(type),
        layout(paths::make_layout(type)),
        file(open_and_check(filepath, layout, has_mc)),
        hits(file, layout.hits),
        event_to_hits(file, layout.event_to_hits),
        events(Table<EventRow>(file, paths::kEvents).read_all())
    {
        // Trigger information is optional.
        if (file.exist(paths::data(paths::kExtTrigs)) && LinkReader::exists(file, layout.event_to_ext_trigs))
        {
            ext_trigs = Table<ExtTrig>(file, paths::kExtTrigs).read_all();
            event_to_ext_trigs.emplace(file, layout.event_to_ext_trigs);
        }

        if (has_mc)
            truth.emplace(file, layout);
    }

    // An event with any trigger on IO group 5 is labelled 5, otherwise it gets
    // the IO group of its first trigger.
    int32_t find_trigger_id(size_t event_index) const
    {
        if (!event_to_ext_trigs)
            return ndlar::kInvalidTrigger;

        std::vector<int32_t> io_groups;
        for (const uint32_t row : event_to_ext_trigs->load(event_index, event_index).all(event_index))
            if (row < ext_trigs.size())
                io_groups.push_back(ext_trigs[row].iogroup);

        if (std::all_of(io_groups.begin(), io_groups.end(), [](int32_t group) { return group == 0; }))
            return ndlar::kInvalidTrigger;

        const bool has_group_5 = std::find(io_groups.begin(), io_groups.end(), 5) != io_groups.end();
        return has_group_5 ? 5 : io_groups.front();
    }

    paths::HitType hit_type;
    paths::Layout layout;
    HighFive::File file;

    Table<CaloHit> hits;
    LinkReader event_to_hits;
    std::vector<EventRow> events;

    std::vector<ExtTrig> ext_trigs;
    std::optional<LinkReader> event_to_ext_trigs;

    std::optional<TruthReaders> truth;
};

HDF5EventProvider::HDF5EventProvider(const std::string &filepath, paths::HitType hit_type, bool has_mc) :
    impl_(std::make_unique<Impl>(filepath, hit_type, has_mc))
{
}

HDF5EventProvider::~HDF5EventProvider() = default;

size_t HDF5EventProvider::get_num_events() const
{
    return impl_->events.size();
}

EventProducts HDF5EventProvider::get_event(size_t event_index) const
{
    if (event_index >= impl_->events.size())
        throw std::out_of_range("Event index out of range");

    const EventRow &event = impl_->events[event_index];

    EventProducts out;
    out.event_id = static_cast<int32_t>(event.id);
    out.trigger_id = impl_->find_trigger_id(event_index);

    // Untriggered events can have timestamps too large to store, which are left
    // as unknown.
    if (out.trigger_id != ndlar::kInvalidTrigger || event.ts_start <= INT32_MAX)
    {
        out.event_start_t = static_cast<int32_t>(event.ts_start);
        out.event_end_t = static_cast<int32_t>(event.ts_end);
        out.unix_ts = static_cast<int32_t>(event.unix_ts);
        out.unix_ts_usec = static_cast<int32_t>(event.unix_ts_usec);
    }

    const std::vector<uint32_t> hit_rows = impl_->event_to_hits.load(event_index, event_index).all(event_index);
    const std::vector<CaloHit> hits = impl_->hits.read_rows(hit_rows);
    add_hits(hits, out);

    if (!impl_->truth)
        return out;

    // Every hit gets an entry, even if it ends up empty.
    out.hit_packetFrac.resize(hits.size());
    out.hit_pdg.resize(hits.size());
    out.hit_segmentID.resize(hits.size());
    out.hit_particleID.resize(hits.size());
    out.hit_particleIDLocal.resize(hits.size());
    out.hit_vertexID.resize(hits.size());

    // Events with fewer than two hits are given no truth, matching the original
    // Python conversion.
    if (hits.size() < 2)
        return out;

    const TruthReaders &truth = *impl_->truth;
    std::vector<uint32_t> prompt_hits;
    if (impl_->hit_type == paths::HitType::Prompt)
        prompt_hits = hit_rows;
    else
        prompt_hits = truth.event_to_prompt_hits.load(event_index, event_index).all(event_index);

    const std::optional<int64_t> spill_id = find_spill_id(truth, prompt_hits);
    if (!spill_id)
        return out;
    out.spill_id = *spill_id;

    add_hit_truth(truth, hits, out);
    append_trajectories(read_spill(truth.trajectories, truth.trajectory_rows, out.spill_id), out);
    append_interactions(read_spill(truth.interactions, truth.interaction_rows, out.spill_id), out);

    return out;
}

} // namespace ndlar::hdf5
