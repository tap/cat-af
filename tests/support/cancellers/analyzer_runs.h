/// @file analyzer_runs.h
/// @brief Every result an analyzer completes, taken under any split into calls.
//
// Copyright 2026 Timothy Place
//
// catenae's results_of (its tests/analyzer_support.h, NOTICE.md), copied because catenae's own
// battery support is catenae's: the howl detector's battery runs it under splits.

#ifndef CAT_AF_TESTS_SUPPORT_CANCELLERS_ANALYZER_RUNS_H
#define CAT_AF_TESTS_SUPPORT_CANCELLERS_ANALYZER_RUNS_H

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/analyzer_traits.h"
#include "catenae/span.h"
#include "catenae_test/harness.h"

namespace cat_af_test {

    /// Every result `analyzer` completes over `in` from reset, in calls of 1 to `largest` frames
    /// (`largest` at most a hop, so no call completes two); in one call when `largest` is 0
    /// and the input is a whole number of hops, the last result alone.
    template <typename A>
    std::vector<typename A::result_type> results_of(const A&                                               analyzer,
                                                    const std::vector<typename A::input_port::value_type>& in,
                                                    std::size_t largest, std::uint32_t seed) {
        using traits                    = catenae::analyzer_traits<A>;
        using value_type                = typename A::input_port::value_type;
        constexpr std::size_t per_frame = A::input_port::values_per_frame;
        auto                  st        = std::make_unique<typename traits::state>();
        std::memset(st.get(), 0x5A, sizeof(typename traits::state)); // reset must not read it
        if constexpr (traits::rests_at_zero) {
            std::memset(st.get(), 0, sizeof(typename traits::state));
        }
        else {
            analyzer.reset(*st);
        }
        std::vector<typename A::result_type> out;
        const std::size_t                    frames = in.size() / per_frame;
        const std::vector<std::size_t>       sizes =
            largest == 0 ? std::vector<std::size_t>{frames} : catenae_test::splits(frames, largest, seed);
        std::size_t   at   = 0;
        std::uint32_t seen = 0;
        for (const std::size_t n : sizes) {
            analyzer.analyze(*st, catenae::span<const value_type>(in.data() + at * per_frame, n * per_frame));
            at += n;
            const std::uint32_t ready = analyzer.results_ready(*st);
            if (ready != seen) {
                EXPECT_TRUE(largest == 0 || ready - seen == 1u) << "a call of at most a hop completed two results";
                out.push_back(analyzer.result(*st));
                seen = ready;
            }
        }
        return out;
    }

} // namespace cat_af_test

#endif // CAT_AF_TESTS_SUPPORT_CANCELLERS_ANALYZER_RUNS_H
