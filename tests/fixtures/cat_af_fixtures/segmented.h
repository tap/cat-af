/// @file segmented.h
/// @brief A fixture stage that takes a group of frames at a time, for the loop's forward chain.
//
// Copyright 2026 Timothy Place
//
// Test code, not library code: catenae's segmented_stage (its tests/fixtures/catenae_fixtures/stages.h,
// NOTICE.md), copied because catenae's own fixtures are catenae's. The battery puts it in a loop's
// forward chain to see a segmented stage there.
//
//   segmented_stage<Ch, Hop>  1:1 in whole groups: holds frames until Hop have arrived, then writes
//                             them. input_group Hop, max_shortfall Hop - 1, output_quantum Hop.

#ifndef CAT_AF_TESTS_FIXTURES_CAT_AF_FIXTURES_SEGMENTED_H
#define CAT_AF_TESTS_FIXTURES_CAT_AF_FIXTURES_SEGMENTED_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "catenae/port.h"
#include "catenae/ratio.h"
#include "catenae/span.h"
#include "catenae/stage_traits.h"

namespace cat_af_fixtures {

    /// 1:1 in groups of Hop frames: a stand-in for a transform region.
    template <std::size_t Ch, std::size_t Hop>
    class segmented_stage {
      public:
        using input_port  = catenae::port<float, Ch>;
        using output_port = catenae::port<float, Ch>;
        static constexpr catenae::ratio rate_ratio{1, 1};
        static constexpr std::size_t    input_group = Hop;
        static constexpr catenae::ratio max_shortfall{static_cast<std::uint32_t>(Hop - 1), 1};
        static constexpr catenae::ratio max_lead{0, 1};
        static constexpr std::size_t    output_quantum    = Hop;
        static constexpr bool           is_in_place       = false;
        static constexpr bool           has_exact_latency = true;
        static constexpr catenae::ratio exact_latency{0, 1};
        static constexpr bool           rests_at_zero = true;

        struct state {
            std::array<float, Hop * Ch> held;
            std::uint32_t               count; // frames held, below Hop
        };

        using workspace = catenae::no_workspace;

        std::size_t run(state& st, workspace&, catenae::span<const float> in, catenae::span<float> out) const noexcept {
            std::size_t written = 0;
            for (std::size_t frame = 0; frame < in.size() / Ch; ++frame) {
                for (std::size_t c = 0; c < Ch; ++c) {
                    st.held[st.count * Ch + c] = in[frame * Ch + c];
                }
                if (++st.count == Hop) {
                    for (std::size_t i = 0; i < Hop * Ch; ++i) {
                        out[written * Ch + i] = st.held[i];
                    }
                    written += Hop;
                    st.count = 0;
                }
            }
            return written;
        }

        static constexpr std::size_t outputs_for(const state& st, std::size_t n) noexcept {
            return (st.count + n) / Hop * Hop;
        }

        static constexpr std::size_t frames_needed(const state& st, std::size_t k) noexcept {
            return k == 0 ? 0 : (k + Hop - 1) / Hop * Hop - st.count;
        }

        static constexpr std::size_t max_outputs_for(std::size_t n) noexcept {
            return (Hop - 1 + n) / Hop * Hop;
        }

        static constexpr std::size_t outputs_from_rest(std::size_t n) noexcept {
            return n / Hop * Hop;
        }

        catenae::stage_latency latency() const noexcept {
            return {0.0f, 0.0f};
        }

        std::size_t tail_frames() const noexcept {
            return Hop - 1;
        }

        std::size_t practical_tail_frames() const noexcept {
            return Hop - 1;
        }

        float flush_residue() const noexcept {
            return 0.0f;
        }
    };

} // namespace cat_af_fixtures


namespace catenae {

    template <std::size_t Ch, std::size_t Hop>
    struct is_stage<cat_af_fixtures::segmented_stage<Ch, Hop>> : std::true_type {};

} // namespace catenae

#endif // CAT_AF_TESTS_FIXTURES_CAT_AF_FIXTURES_SEGMENTED_H
