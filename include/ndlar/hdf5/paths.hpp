#pragma once

// Where everything lives inside an h5flow file. If the file format changes, this
// should be the only file with HDF5 paths that needs editing.
//
// An h5flow file only has two kinds of thing:
//
//   Table  A list of rows, e.g. every hit in the file. A table called
//          "charge/packets" is stored in the dataset "charge/packets/data".
//
//   Link   A record of which rows in one table go with which rows in another,
//          e.g. which packets made a given hit. A link from table A to table B
//          is stored in two datasets:
//
//            A/ref/B/ref         pairs of (row in A, row in B)
//            A/ref/B/ref_region  for each row in A, the [start, stop) range of
//                                the pairs above that need to be searched
//
// You can list the contents of any file with `h5ls -r <file>`.

#include <string>

namespace ndlar::hdf5::paths
{

enum class HitType
{
    Prompt,
    Merged,
    Final
};

inline std::string to_string(HitType type)
{
    switch (type)
    {
        case HitType::Merged:
            return "merged";
        case HitType::Final:
            return "final";
        default:
            return "prompt";
    }
}

// The dataset holding the rows of a table.
inline std::string data(const std::string &table)
{
    return table + "/data";
}

struct Link
{
    std::string from;
    std::string to;

    std::string refs() const
    {
        return from + "/ref/" + to + "/ref";
    }
    std::string regions() const
    {
        return from + "/ref/" + to + "/ref_region";
    }
};

// Tables that are the same whatever type of hit is being read.
inline const std::string kEvents = "charge/events";
inline const std::string kExtTrigs = "charge/ext_trigs";
inline const std::string kPackets = "charge/packets";
inline const std::string kSegments = "mc_truth/segments";
inline const std::string kTrajectories = "mc_truth/trajectories";
inline const std::string kInteractions = "mc_truth/interactions";

inline std::string hit_table(HitType type)
{
    return "charge/calib_" + to_string(type) + "_hits";
}

inline std::string backtrack_table(HitType type)
{
    return "mc_truth/calib_" + to_string(type) + "_hit_backtrack";
}

// Every table and link needed to read one type of hit.
struct Layout
{
    // The hits that get written out.
    std::string hits;
    // For each hit, how much each true segment contributed to it.
    std::string backtrack;

    Link event_to_hits;
    Link event_to_ext_trigs;
    Link hit_to_backtrack;

    // Used to find which simulated spill an event came from, by following
    // event -> prompt hits -> packets -> true segments. This always goes via
    // the prompt hits, as merged hits have no link to packets.
    Link event_to_prompt_hits;
    Link prompt_hit_to_packet;
    Link packet_to_segment;
};

inline Layout make_layout(HitType type)
{
    // "final" hits have no usable backtrack links of their own. Each one keeps
    // the ID of a prompt hit, so the prompt truth is looked up with that ID.
    const HitType truth_type = (type == HitType::Final) ? HitType::Prompt : type;
    const std::string prompt_hits = hit_table(HitType::Prompt);

    Layout layout;
    layout.hits = hit_table(type);
    layout.backtrack = backtrack_table(truth_type);

    layout.event_to_hits = {kEvents, layout.hits};
    layout.event_to_ext_trigs = {kEvents, kExtTrigs};
    layout.hit_to_backtrack = {hit_table(truth_type), layout.backtrack};

    layout.event_to_prompt_hits = {kEvents, prompt_hits};
    layout.prompt_hit_to_packet = {prompt_hits, kPackets};
    layout.packet_to_segment = {kPackets, kSegments};

    return layout;
}

// Dynamic paths that depend on the hit type
struct PathResolver
{
    std::string hit_key;
    std::string truth_key;

    explicit PathResolver(HitType type = HitType::Prompt)
    {
        hit_key = to_string(type);

        // Fallback: Final hits use Prompt truth references
        // TODO: Is this desired? It matches the Python exactly.
        if (type == HitType::Final)
        {
            truth_key = "prompt";
        }
        else
        {
            truth_key = hit_key;
        }
    }

    // Dynamic Datasets
    std::string hits() const
    {
        return "charge/calib_" + hit_key + "_hits/data";
    }
    std::string hit_backtrack() const
    {
        return "mc_truth/calib_" + truth_key + "_hit_backtrack/data";
    }

    // Dynamic Ref Regions
    std::string event_to_hits_reg() const
    {
        return "charge/events/ref/charge/calib_" + hit_key + "_hits/ref_region";
    }
    std::string hit_to_packet_reg() const
    {
        return "charge/calib_" + truth_key + "_hits/ref/charge/packets/ref_region";
    }
    std::string hit_to_backtrack_reg() const
    {
        return "charge/calib_" + truth_key + "_hits/ref/mc_truth/calib_" + truth_key + "_hit_backtrack/ref_region";
    }

    // Dynamic Ref Data
    std::string hit_to_packet_ref() const
    {
        return "charge/calib_" + truth_key + "_hits/ref/charge/packets/ref";
    }
    std::string hit_to_backtrack_ref() const
    {
        return "charge/calib_" + truth_key + "_hits/ref/mc_truth/calib_" + truth_key + "_hit_backtrack/ref";
    }
};

// Static dataset paths that do not depend on the hit type
namespace dataset
{
inline constexpr const char *kEvents = "charge/events/data";
inline constexpr const char *kExtTrigs = "charge/ext_trigs/data";
inline constexpr const char *kPacketFraction = "mc_truth/packet_fraction/data";
inline constexpr const char *kSegments = "mc_truth/segments/data";
inline constexpr const char *kTrajectories = "mc_truth/trajectories/data";
inline constexpr const char *kInteractions = "mc_truth/interactions/data";
} // namespace dataset

namespace ref_region
{
inline constexpr const char *kPacketToSegment = "charge/packets/ref/mc_truth/segments/ref_region";
inline constexpr const char *kEventToExtTrigs = "charge/events/ref/charge/ext_trigs/ref_region";
} // namespace ref_region

namespace ref_data
{
inline constexpr const char *kPacketToSegment = "charge/packets/ref/mc_truth/segments/ref";
inline constexpr const char *kEventToExtTrigs = "charge/events/ref/charge/ext_trigs/ref";
} // namespace ref_data

} // namespace ndlar::hdf5::paths
