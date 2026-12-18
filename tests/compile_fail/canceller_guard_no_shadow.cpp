// Copyright 2026 Timothy Place
//
// A howl guard on a canceller without a shadow, whose ratio it reads.
// @relation(CAF-CANCELLER-046, scope=line)
// Expect: a howl guard reads the shadow ratio

#include <cstddef>

#include "cat_af/canceller.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_shadow = 1;
#else
    constexpr std::size_t k_shadow = 0;
#endif

    using guard_t = cat_af::howl_guard<float, 1>;

    static_assert(
        sizeof(cat_af::canceller<float, 1, 1, 64, 2, cat_af::kalman, cat_af::no_prewhitening, guard_t, k_shadow>) > 0,
        "the type is formed");

} // namespace cf
