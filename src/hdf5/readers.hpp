#pragma once

// Reading tables and following links. See ndlar/hdf5/paths.hpp for what those are.

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <optional>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

#include <highfive/H5DataSet.hpp>
#include <highfive/H5File.hpp>

#include "hdf5/schema.hpp"
#include "ndlar/common.hpp"
#include "ndlar/hdf5/paths.hpp"

namespace ndlar::hdf5
{

// Reads rows of one table.
template <typename Row>
class Table
{
public:
    Table(const HighFive::File &file, const std::string &table) :
        dset_(file.getDataSet(paths::data(table))),
        size_(dset_.getDimensions()[0])
    {
    }

    size_t size() const
    {
        return size_;
    }

    // Rows [first, first + count), trimmed to the end of the table.
    std::vector<Row> read(size_t first, size_t count) const
    {
        std::vector<Row> rows;
        if (first < size_ && count > 0)
            dset_.select({first}, {std::min(count, size_ - first)}).read(rows);
        return rows;
    }

    std::vector<Row> read_all() const
    {
        return read(0, size_);
    }

    // The requested rows, in the order given. Indices past the end of the table
    // are skipped. Nearby rows are fetched in a single read.
    template <typename Index>
    std::vector<Row> read_rows(const std::vector<Index> &indices) const
    {
        std::vector<Row> rows;
        rows.reserve(indices.size());

        size_t i = 0;
        while (i < indices.size())
        {
            const size_t first = indices[i];
            size_t last = first;
            size_t end = i + 1;
            while (end < indices.size() && indices[end] >= last && indices[end] - last <= ndlar::kReadGapTolerance + 1)
                last = indices[end++];

            const std::vector<Row> block = read(first, last - first + 1);
            for (; i < end; ++i)
                if (indices[i] - first < block.size())
                    rows.push_back(block[indices[i] - first]);
        }
        return rows;
    }

    // For tables with an event_id column: which rows belong to each event_id.
    std::unordered_map<int64_t, std::vector<size_t>> rows_by_event() const
    {
        std::vector<EventIdOnly> ids;
        if (size_ > 0)
            dset_.select({0}, {size_}).read(ids);

        std::unordered_map<int64_t, std::vector<size_t>> index;
        for (size_t row = 0; row < ids.size(); ++row)
            index[ids[row].event_id].push_back(row);
        return index;
    }

private:
    HighFive::DataSet dset_;
    size_t size_;
};

// One true segment's contribution to a hit.
struct Contribution
{
    int64_t segment_id;
    double fraction;
};

// Reads a backtrack table. Each row has a fixed number of slots for the segments
// that contributed to a hit, with unused slots having a fraction of zero. The
// number of slots varies (20 for prompt hits, 600 for merged), so is read from
// the file.
class BacktrackTable
{
public:
    BacktrackTable(const HighFive::File &file, const std::string &table) :
        dset_(file.getDataSet(paths::data(table))),
        size_(dset_.getDimensions()[0]),
        slots_(count_slots(dset_))
    {
    }

    size_t size() const
    {
        return size_;
    }

    // The contributions in each of the requested rows, with unused slots removed.
    // The indices must be sorted, and within the table.
    std::vector<std::vector<Contribution>> read_rows(const std::vector<uint32_t> &indices) const
    {
        // Each row is read as all of the segment IDs, followed by all of the fractions.
        static_assert(sizeof(int64_t) == sizeof(double));
        const size_t row_bytes = slots_ * (sizeof(int64_t) + sizeof(double));
        const HighFive::CompoundType row_type({{"segment_ids", detail::ArrayType(HighFive::AtomicType<int64_t>{}, slots_), 0},
                                                  {"fraction", detail::ArrayType(HighFive::AtomicType<double>{}, slots_), slots_ * sizeof(int64_t)}},
            row_bytes);

        // Rows can be large, so limit how many are held in memory at once.
        const size_t max_block_rows = std::max<size_t>(1, kMaxBlockBytes / row_bytes);

        std::vector<std::vector<Contribution>> result(indices.size());
        std::vector<char> buffer;

        size_t i = 0;
        while (i < indices.size())
        {
            const size_t first = indices[i];
            size_t end = i + 1;
            while (end < indices.size() && indices[end] - first < max_block_rows && indices[end] - indices[end - 1] <= ndlar::kReadGapTolerance + 1)
                ++end;

            const size_t count = indices[end - 1] - first + 1;
            buffer.resize(count * row_bytes);
            dset_.select({first}, {count}).read_raw(buffer.data(), row_type);

            for (; i < end; ++i)
            {
                const char *row = buffer.data() + (indices[i] - first) * row_bytes;
                for (size_t slot = 0; slot < slots_; ++slot)
                {
                    Contribution c;
                    std::memcpy(&c.fraction, row + (slots_ + slot) * sizeof(double), sizeof(double));
                    if (c.fraction == 0.0)
                        continue;

                    std::memcpy(&c.segment_id, row + slot * sizeof(int64_t), sizeof(int64_t));
                    result[i].push_back(c);
                }
            }
        }
        return result;
    }

private:
    static constexpr size_t kMaxBlockBytes = 32 * 1024 * 1024;

    // The length of the "fraction" array column.
    static size_t count_slots(const HighFive::DataSet &dset)
    {
        const HighFive::DataType row_type = dset.getDataType();
        const int member = H5Tget_member_index(row_type.getId(), "fraction");
        if (member < 0)
            throw std::runtime_error("Backtrack table has no 'fraction' column: " + dset.getPath());

        const hid_t column_type = H5Tget_member_type(row_type.getId(), member);
        hsize_t slots = 0;
        const bool ok = H5Tget_array_ndims(column_type) == 1 && H5Tget_array_dims2(column_type, &slots) == 1;
        H5Tclose(column_type);

        if (!ok)
            throw std::runtime_error("Unexpected 'fraction' column type in: " + dset.getPath());
        return slots;
    }

    HighFive::DataSet dset_;
    size_t size_;
    size_t slots_;
};

using RefPair = std::array<uint32_t, 2>;

// The part of a link covering a range of "from" rows, held in memory.
class LinkedRows
{
public:
    LinkedRows() = default;
    LinkedRows(size_t first_row, std::vector<RefRegion> regions, size_t first_pair, std::vector<RefPair> pairs, int from_column) :
        first_row_(first_row),
        regions_(std::move(regions)),
        first_pair_(first_pair),
        pairs_(std::move(pairs)),
        from_column_(from_column)
    {
    }

    // Call fn(to_row) for each row linked to from_row, until fn returns false.
    template <typename Fn>
    void for_each(size_t from_row, Fn &&fn) const
    {
        if (from_row < first_row_ || from_row - first_row_ >= regions_.size())
            return;

        const RefRegion &region = regions_[from_row - first_row_];
        if (!is_valid(region))
            return;

        for (size_t i = region.start; i < static_cast<size_t>(region.stop); ++i)
        {
            if (i - first_pair_ >= pairs_.size())
                return;

            // A region can include pairs belonging to other rows, so check.
            const RefPair &pair = pairs_[i - first_pair_];
            if (pair[from_column_] == from_row && !fn(pair[1 - from_column_]))
                return;
        }
    }

    // All rows linked to from_row.
    std::vector<uint32_t> all(size_t from_row) const
    {
        std::vector<uint32_t> rows;
        for_each(from_row,
            [&](uint32_t to_row)
            {
                rows.push_back(to_row);
                return true;
            });
        return rows;
    }

    // The first row linked to from_row, if there is one.
    std::optional<uint32_t> first(size_t from_row) const
    {
        std::optional<uint32_t> result;
        for_each(from_row,
            [&](uint32_t to_row)
            {
                result = to_row;
                return false;
            });
        return result;
    }

    static bool is_valid(const RefRegion &region)
    {
        return region.start >= 0 && region.stop > region.start;
    }

private:
    size_t first_row_ = 0;
    std::vector<RefRegion> regions_;
    size_t first_pair_ = 0;
    std::vector<RefPair> pairs_;
    int from_column_ = 0;
};

// Follows one link, e.g. "which packets made this hit?"
class LinkReader
{
public:
    LinkReader(const HighFive::File &file, const paths::Link &link) :
        regions_(file.getDataSet(link.regions())),
        // The pairs are only stored once, under whichever table h5flow treated
        // as the parent. That table is always in column 0.
        refs_(file.getDataSet(file.exist(link.refs()) ? link.refs() : paths::Link{link.to, link.from}.refs())),
        from_column_(file.exist(link.refs()) ? 0 : 1)
    {
    }

    static bool exists(const HighFive::File &file, const paths::Link &link)
    {
        return file.exist(link.regions()) && (file.exist(link.refs()) || file.exist(paths::Link{link.to, link.from}.refs()));
    }

    // Load the link for every "from" row in [first_row, last_row].
    LinkedRows load(size_t first_row, size_t last_row) const
    {
        const size_t row_count = regions_.getDimensions()[0];
        if (first_row >= row_count || last_row < first_row)
            return {};

        std::vector<RefRegion> regions;
        regions_.select({first_row}, {std::min(last_row - first_row + 1, row_count - first_row)}).read(regions);

        size_t first_pair = SIZE_MAX, end_pair = 0;
        for (const RefRegion &region : regions)
        {
            if (!LinkedRows::is_valid(region))
                continue;

            first_pair = std::min(first_pair, static_cast<size_t>(region.start));
            end_pair = std::max(end_pair, static_cast<size_t>(region.stop));
        }

        std::vector<RefPair> pairs;
        const std::vector<size_t> dims = refs_.getDimensions();
        end_pair = std::min(end_pair, dims[0]);

        if (first_pair < end_pair)
        {
            // The pairs are stored as either [N, 2] or [N] of a 2-element type.
            if (dims.size() == 2)
                refs_.select({first_pair, 0}, {end_pair - first_pair, 2}).read(pairs);
            else
                refs_.select({first_pair}, {end_pair - first_pair}).read(pairs);
        }

        return LinkedRows(first_row, std::move(regions), first_pair, std::move(pairs), from_column_);
    }

    // Load the link for a set of "from" rows.
    LinkedRows load(const std::vector<uint32_t> &from_rows) const
    {
        if (from_rows.empty())
            return {};

        const auto [min, max] = std::minmax_element(from_rows.begin(), from_rows.end());
        return load(*min, *max);
    }

private:
    HighFive::DataSet regions_;
    HighFive::DataSet refs_;
    int from_column_;
};

// Collects the tables and links a file is missing, so that they can all be
// reported at once. Each reader lists what it needs in a check() function.
class MissingDatasets
{
public:
    explicit MissingDatasets(const HighFive::File &file) :
        file_(file)
    {
    }

    void need_table(const std::string &table)
    {
        if (!file_.exist(paths::data(table)))
            missing_ += "\n  " + paths::data(table);
    }

    void need_link(const paths::Link &link)
    {
        if (!LinkReader::exists(file_, link))
            missing_ += "\n  " + link.regions() + " (and the matching ref dataset)";
    }

    bool any() const
    {
        return !missing_.empty();
    }

    // One line per missing dataset, each starting with a newline.
    const std::string &list() const
    {
        return missing_;
    }

private:
    const HighFive::File &file_;
    std::string missing_;
};

} // namespace ndlar::hdf5
