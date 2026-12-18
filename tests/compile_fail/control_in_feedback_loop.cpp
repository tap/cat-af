// Copyright 2026 Timothy Place
//
// A loop whose forward chain takes a control: feedback_loop carries no control.
// @relation(CAF-FEEDBACK-LOOP-001, CAT-CONTROL-008, scope=line)
// Expect: cat_af: feedback_loop<> carries no control

#include <cstddef>

#include "cat_af/canceller.h"
#include "cat_af/feedback_loop.h"
#include "cat_af_fixtures/controlled.h"
#include "catenae/mix.h"

using canceller_t = cat_af::canceller<float, 1, 1, 16, 2>;
constexpr catenae::mix<float, 3, 1> k_bus{{0.0f, 1.0f, 0.0f}, 0};
#ifdef CATENAE_CF_CONTROL
using forward_t = decltype(catenae::chain(k_bus));
#else
using forward_t = decltype(k_bus | cat_af_fixtures::swept<1>{});
#endif
using loop_t = cat_af::feedback_loop<canceller_t, forward_t, 64>;

std::size_t run_loop(const loop_t& loop, loop_t::state& st, loop_t::workspace& ws, catenae::span<const float> in,
                     catenae::span<float> out) noexcept;


std::size_t run_loop(const loop_t& loop, loop_t::state& st, loop_t::workspace& ws, catenae::span<const float> in,
                     catenae::span<float> out) noexcept {
    return loop.run(st, ws, in, out);
}
