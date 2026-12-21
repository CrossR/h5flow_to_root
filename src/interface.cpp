#include "ndlar/interface.hpp"

#include <algorithm>
#include <climits>
#include <optional>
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
            truth.emplace(file, layout, type);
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

    // The ID, timestamps and trigger of an event.
    void add_event_info(size_t event_index, EventProducts &out) const
    {
        const EventRow &event = events[event_index];

        out.event_id = static_cast<int32_t>(event.id);
        out.trigger_id = find_trigger_id(event_index);

        // Untriggered events can have timestamps too large to store, which are left
        // as unknown.
        if (out.trigger_id != ndlar::kInvalidTrigger || event.ts_start <= INT32_MAX)
        {
            out.event_start_t = static_cast<int32_t>(event.ts_start);
            out.event_end_t = static_cast<int32_t>(event.ts_end);
            out.unix_ts = static_cast<int32_t>(event.unix_ts);
            out.unix_ts_usec = static_cast<int32_t>(event.unix_ts_usec);
        }
    }

    paths::Layout layout;
    HighFive::File file;

    Table<CaloHit> hits;
    LinkReader event_to_hits;
    std::vector<EventRow> events;

    std::vector<ExtTrig> ext_trigs;
    std::optional<LinkReader> event_to_ext_trigs;

    std::optional<TruthReader> truth;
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

    EventProducts out;
    impl_->add_event_info(event_index, out);

    const std::vector<uint32_t> hit_rows = impl_->event_to_hits.load(event_index, event_index).all(event_index);
    const std::vector<CaloHit> hits = impl_->hits.read_rows(hit_rows);
    add_hits(hits, out);

    if (impl_->truth)
        impl_->truth->read(event_index, hit_rows, hits, out);

    return out;
}

} // namespace ndlar::hdf5
