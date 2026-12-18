// Copyright 2026 Timothy Place
//
// A canceller whose filter has no partition.
// @relation(CAF-CANCELLER-017, scope=line)
// Expect: a canceller's filter has a partition at least

#include "cat_af/canceller.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_partitions = 1;
#else
    constexpr std::size_t k_partitions = 0;
#endif

    static_assert(sizeof(cat_af::canceller<float, 1, 1, 64, k_partitions, cat_af::kalman, cat_af::no_prewhitening,
                                           cat_af::no_guard, 0>)
                      > 0,
                  "the type is formed");

} // namespace cf
