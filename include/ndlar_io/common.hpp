#pragma once

#include <climits>
#include <cstddef>
#include <cstdint>

namespace ndlar_io
{
// Number of hits to print out debug information for when printing out event products.
static constexpr int kDebugMatchPrintLimit = 3;
// Invalid trigger ID value to use when an event has no trigger ID.
static constexpr int32_t kInvalidTrigger = INT32_MAX;
// Value to use when an event has no usable timestamp.
static constexpr int32_t kUnknownTime = -5;
// An event with a trigger on this IO group is always labelled with it, whatever
// other triggers it has.
static constexpr int32_t kPriorityTriggerIoGroup = 5;
// Events with fewer hits than this are given no MC truth, to match the original
// Python conversion.
static constexpr size_t kMinHitsForTruth = 2;
// Conversion factor from MeV to GeV.
static constexpr float kMeVToGeV = 1.0e-3f;
// When reading scattered rows, gaps up to this size are read through rather
// than starting a new read.
static constexpr size_t kReadGapTolerance = 256;

} // namespace ndlar_io
