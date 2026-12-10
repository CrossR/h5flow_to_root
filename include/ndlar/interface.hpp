#pragma once

#include <memory>
#include <string>

#include "ndlar/hdf5/paths.hpp"
#include "ndlar/hdf5/types.hpp"

namespace ndlar::hdf5
{

// Reads events from an h5flow file, one at a time.
class HDF5EventProvider
{
public:
    // Opens the file. Throws std::runtime_error, naming the missing datasets,
    // if the file doesn't have what is needed. Set has_mc to false for data.
    explicit HDF5EventProvider(const std::string &filepath, paths::HitType hit_type = paths::HitType::Prompt, bool has_mc = true);
    ~HDF5EventProvider();

    // Returns the total number of events in the file
    size_t get_num_events() const;

    // Returns the hits, and for MC the truth information, for a single event.
    EventProducts get_event(size_t event_index) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace ndlar::hdf5
