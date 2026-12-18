// Copyright 2026 Timothy Place
//
// A canceller whose shadow has more partitions than its filter.
// @relation(CAF-CANCELLER-017, scope=line)
// Expect: a canceller's shadow has at most its partitions

#include "cat_af/canceller.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_shadow = 2;
#else
    constexpr std::size_t k_shadow = 3;
#endif

    static_assert(sizeof(cat_af::canceller<float, 1, 1, 64, 2, cat_af::kalman, cat_af::no_prewhitening,
                                           cat_af::no_guard, k_shadow>)
                      > 0,
                  "the type is formed");

} // namespace cf
