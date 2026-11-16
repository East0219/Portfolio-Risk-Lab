#pragma once

#include <cstddef>

namespace risktree {

// Shared by linear and future tree queries. Indices address the original input.
// Rates are fractions (0.2 means 20%). On exact ties choose the earliest index;
// for MDD choose the lexicographically earliest (peak, trough) pair, including
// ties created by rounding distinct mathematical drawdowns to the same double.
// Zero MDD uses (begin, begin). Empty ranges return nullopt, not this structure.
struct RiskResult {
    double maxPrice;
    double minPrice;
    double maxDrawdown;
    std::size_t maxIndex;
    std::size_t minIndex;
    std::size_t drawdownPeakIndex;
    std::size_t drawdownTroughIndex;
};

} // namespace risktree
