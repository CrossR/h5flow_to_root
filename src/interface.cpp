#include "ndlar_io/interface.hpp"

#include <algorithm>
#include <climits>
#include <optional>
#include <stdexcept>

#include <highfive/H5File.hpp>

#include "hdf5/readers.hpp"
#include "hdf5/truth.hpp"
#include "lzf_filter.h"

namespace ndlar_io
{

namespace
{

// The tables and links needed to read the hits and event info.
void check_event_tables(MissingDatasets &missing, const paths::Layout &layout)
{
    missing.need_table(paths::kEvents);
    missing.need_table(layout.hits);
    missing.need_link(layout.event_to_hits);
}

// Open the file, after checking it has everything we are going to read, so that
// a problem is reported with the names of everything that is missing.
HighFive::File open_and_check(const std::string &filepath, const paths::Layout &layout, bool has_mc)
{
    // Needed to read LZF compressed files, such as 2x2 data.
    if (register_lzf() < 0)
        throw std::runtime_error("Failed to register the HDF5 LZF filter");

    HighFive::File file(filepath, HighFive::File::ReadOnly);

    MissingDatasets missing(file);
    check_event_tables(missing, layout);
    if (has_mc)
        TruthReader::check(missing, layout);

    if (missing.any())
    {
        const std::string hint = has_mc ? "\nIf this is a data file, use --data." : "";
        throw std::runtime_error(filepath + " is missing:" + missing.list() + hint);
    }

    return file;
}

void add_hits(const std::vector<CaloHit> &hits, EventProducts &out)
{
    for (const CaloHit &hit : hits)
    {
        out.hits.x.push_back(hit.x);
        out.hits.y.push_back(hit.y);
        out.hits.z.push_back(hit.z);
        out.hits.charge.push_back(hit.Q);
        out.hits.E.push_back(hit.E);
        out.hits.ts.push_back(hit.ts_pps);
        out.hits.io_group.push_back(hit.io_group);
        out.hits.io_channel.push_back(hit.io_channel);
        out.hits.chip_id.push_back(hit.chip_id);
        out.hits.channel_id.push_back(hit.channel_id);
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

    // An event with any trigger on the priority IO group is labelled with it,
    // otherwise it gets the IO group of its first trigger. An event whose
    // triggers are all on IO group 0 has no trigger.
    int32_t find_trigger_id(size_t event_index) const
    {
        if (!event_to_ext_trigs)
            return ndlar_io::kInvalidTrigger;

        std::vector<int32_t> io_groups;
        for (const uint32_t row : event_to_ext_trigs->load(event_index, event_index).all(event_index))
            if (row < ext_trigs.size())
                io_groups.push_back(ext_trigs[row].iogroup);

        if (std::all_of(io_groups.begin(), io_groups.end(), [](int32_t group) { return group == 0; }))
            return ndlar_io::kInvalidTrigger;

        const bool has_priority_group = std::find(io_groups.begin(), io_groups.end(), ndlar_io::kPriorityTriggerIoGroup) != io_groups.end();
        return has_priority_group ? ndlar_io::kPriorityTriggerIoGroup : io_groups.front();
    }

    // Untriggered events can have timestamps too large to store.
    static bool has_storable_timestamp(const EventProducts &out, const EventRow &event)
    {
        return out.info.trigger_id != ndlar_io::kInvalidTrigger || event.ts_start <= INT32_MAX;
    }

    // The ID, timestamps and trigger of an event. Timestamps that can't be
    // stored are left as unknown.
    void add_event_info(size_t event_index, EventProducts &out) const
    {
        const EventRow &event = events[event_index];

        out.info.event_id = static_cast<int32_t>(event.id);
        out.info.trigger_id = find_trigger_id(event_index);

        if (has_storable_timestamp(out, event))
        {
            out.info.event_start_t = static_cast<int32_t>(event.ts_start);
            out.info.event_end_t = static_cast<int32_t>(event.ts_end);
            out.info.unix_ts = static_cast<int32_t>(event.unix_ts);
            out.info.unix_ts_usec = static_cast<int32_t>(event.unix_ts_usec);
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

} // namespace ndlar_io
