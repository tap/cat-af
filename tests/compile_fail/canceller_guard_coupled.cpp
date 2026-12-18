// Copyright 2026 Timothy Place
//
// A howl guard on the coupled Kalman core, whose uncertainty does not fall with alike references.
// @relation(CAF-CANCELLER-061, scope=line)
// Expect: a howl guard reads the Kalman core's uncertainty: a canceller with one is kalman

#include "cat_af/canceller.h"

namespace cf {

    using guard_t = cat_af::howl_guard<float, 1>;
#ifdef CATENAE_CF_CONTROL
    using core_t = cat_af::kalman;
#else
    using core_t = cat_af::coupled_kalman;
#endif

    static_assert(sizeof(cat_af::canceller<float, 2, 1, 64, 2, core_t, cat_af::no_prewhitening, guard_t>) > 0,
                  "the type is formed");

} // namespace cf
