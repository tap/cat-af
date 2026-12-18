// Copyright 2026 Timothy Place
//
// A howl guard whose detector's type decides at a hop other than its canceller's.
// @relation(CAF-HOWL-GUARD-001, scope=line)
// Expect: a guard's detector decides at its canceller's hop

#include <cstddef>

#include "cat_af/canceller.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_hop = 64;
#else
    constexpr std::size_t k_hop = 32;
#endif

    using guard_t     = cat_af::howl_guard<float, 1>;
    using canceller_t = cat_af::canceller<float, 1, 1, k_hop, 2, cat_af::kalman, cat_af::no_prewhitening, guard_t>;

    static_assert(sizeof(canceller_t::state) > 0, "the state is formed");

} // namespace cf
