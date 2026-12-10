#pragma once

// The columns read from each table. Only the columns listed here are read, and
// HDF5 converts from the type in the file to the type given here.
//
// The backtrack tables are the exception, as the width of their columns differs
// between files. They are read by BacktrackTable in readers.hpp.
//
// To read a new column: add a member to the struct, with the same name as the
// column in the file, then add it to the matching NDLAR_TABLE block below.
// `h5ls -v <file>/<table>/data` lists the columns that are available.

#include <array>
#include <cstddef>
#include <cstdint>

#include <hdf5.h>
#include <highfive/H5DataType.hpp>

namespace ndlar::hdf5
{

// charge/calib_<type>_hits
struct CaloHit
{
    uint32_t id;
    float x, y, z, Q, E, ts_pps;
    uint8_t io_group, io_channel, chip_id, channel_id;
};

// charge/events
struct EventRow
{
    int64_t id;
    double ts_start;
    double ts_end;
    int64_t unix_ts;
    int64_t unix_ts_usec;
};

// charge/ext_trigs
struct ExtTrig
{
    int32_t iogroup;
};

// mc_truth/segments
struct TrueSegment
{
    uint32_t segment_id;
    int32_t pdg_id;
    uint32_t file_traj_id;
    uint32_t traj_id;
    uint64_t vertex_id;
    int64_t event_id;
};

// mc_truth/trajectories
struct Trajectory
{
    int64_t event_id;
    std::array<float, 3> xyz_start;
    std::array<float, 3> xyz_end;
    uint32_t file_traj_id;
    uint32_t traj_id;
    int32_t pdg_id;
    float E_start;
    std::array<float, 3> pxyz_start;
    uint64_t vertex_id;
    int64_t parent_id;
};

// mc_truth/interactions
struct Interaction
{
    int64_t event_id;
    uint64_t vertex_id;
    float x_vert;
    float y_vert;
    float z_vert;
    float Enu;
    int32_t nu_pdg;
    std::array<float, 4> nu_4mom;
    uint8_t isCC;
    uint8_t isQES;
    uint8_t isRES;
    uint8_t isDIS;
    uint8_t isMEC;
    uint8_t isCOH;
};

// Just the event_id column, for any table that has one.
struct EventIdOnly
{
    int64_t event_id;
};

// [start, stop) range stored in a link's ref_region dataset.
struct RefRegion
{
    int32_t start;
    int32_t stop;
};

// Helpers to describe the structs above to HDF5.
namespace detail
{

// HighFive has no built-in support for fixed size array columns.
struct ArrayType : public HighFive::DataType
{
    ArrayType(const HighFive::DataType &element, hsize_t size) :
        HighFive::DataType(H5Tarray_create2(element.getId(), 1, &size))
    {
    }
};

template <typename T>
struct Column
{
    static HighFive::DataType type()
    {
        return HighFive::AtomicType<T>{};
    }
};

template <typename T, size_t N>
struct Column<std::array<T, N>>
{
    static HighFive::DataType type()
    {
        return ArrayType(HighFive::AtomicType<T>{}, N);
    }
};

} // namespace detail
} // namespace ndlar::hdf5

#define NDLAR_COLUMN(member) \
    HighFive::CompoundType::member_def(#member, ndlar::hdf5::detail::Column<decltype(Row::member)>::type(), offsetof(Row, member))

#define NDLAR_TABLE(Struct, ...)                                                \
    namespace ndlar::hdf5::detail                                               \
    {                                                                           \
    inline HighFive::CompoundType describe_##Struct()                           \
    {                                                                           \
        using Row = ndlar::hdf5::Struct;                                        \
        return HighFive::CompoundType({__VA_ARGS__}, sizeof(Row));              \
    }                                                                           \
    }                                                                           \
    HIGHFIVE_REGISTER_TYPE(ndlar::hdf5::Struct, ndlar::hdf5::detail::describe_##Struct)

NDLAR_TABLE(CaloHit, NDLAR_COLUMN(id), NDLAR_COLUMN(x), NDLAR_COLUMN(y), NDLAR_COLUMN(z), NDLAR_COLUMN(Q), NDLAR_COLUMN(E),
    NDLAR_COLUMN(ts_pps), NDLAR_COLUMN(io_group), NDLAR_COLUMN(io_channel), NDLAR_COLUMN(chip_id), NDLAR_COLUMN(channel_id))

NDLAR_TABLE(EventRow, NDLAR_COLUMN(id), NDLAR_COLUMN(ts_start), NDLAR_COLUMN(ts_end), NDLAR_COLUMN(unix_ts), NDLAR_COLUMN(unix_ts_usec))

NDLAR_TABLE(ExtTrig, NDLAR_COLUMN(iogroup))

NDLAR_TABLE(TrueSegment, NDLAR_COLUMN(segment_id), NDLAR_COLUMN(pdg_id), NDLAR_COLUMN(file_traj_id), NDLAR_COLUMN(traj_id),
    NDLAR_COLUMN(vertex_id), NDLAR_COLUMN(event_id))

NDLAR_TABLE(Trajectory, NDLAR_COLUMN(event_id), NDLAR_COLUMN(xyz_start), NDLAR_COLUMN(xyz_end), NDLAR_COLUMN(file_traj_id),
    NDLAR_COLUMN(traj_id), NDLAR_COLUMN(pdg_id), NDLAR_COLUMN(E_start), NDLAR_COLUMN(pxyz_start), NDLAR_COLUMN(vertex_id),
    NDLAR_COLUMN(parent_id))

NDLAR_TABLE(Interaction, NDLAR_COLUMN(event_id), NDLAR_COLUMN(vertex_id), NDLAR_COLUMN(x_vert), NDLAR_COLUMN(y_vert),
    NDLAR_COLUMN(z_vert), NDLAR_COLUMN(Enu), NDLAR_COLUMN(nu_pdg), NDLAR_COLUMN(nu_4mom), NDLAR_COLUMN(isCC), NDLAR_COLUMN(isQES),
    NDLAR_COLUMN(isRES), NDLAR_COLUMN(isDIS), NDLAR_COLUMN(isMEC), NDLAR_COLUMN(isCOH))

NDLAR_TABLE(EventIdOnly, NDLAR_COLUMN(event_id))

NDLAR_TABLE(RefRegion, NDLAR_COLUMN(start), NDLAR_COLUMN(stop))

#undef NDLAR_TABLE
#undef NDLAR_COLUMN
