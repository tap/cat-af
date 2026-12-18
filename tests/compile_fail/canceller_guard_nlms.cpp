// Copyright 2026 Timothy Place
//
// A howl guard on the NLMS core, which has no uncertainty for it to read.
// @relation(CAF-CANCELLER-046, scope=line)
// Expect: a howl guard reads the Kalman core's uncertainty

#include "cat_af/canceller.h"

namespace cf {

    using guard_t = cat_af::howl_guard<float, 1>;
#ifdef CATENAE_CF_CONTROL
    using core_t = cat_af::kalman;
#else
    using core_t = cat_af::nlms;
#endif

    static_assert(sizeof(cat_af::canceller<float, 1, 1, 64, 2, core_t, cat_af::no_prewhitening, guard_t>) > 0,
                  "the type is formed");

} // namespace cf
