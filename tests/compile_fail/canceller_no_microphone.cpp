// Copyright 2026 Timothy Place
//
// A canceller with no microphone.
// @relation(CAF-CANCELLER-017, scope=line)
// Expect: a canceller has a reference and a microphone at least

#include "cat_af/canceller.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_mics = 1;
#else
    constexpr std::size_t k_mics = 0;
#endif

    static_assert(sizeof(cat_af::canceller<float, 1, k_mics, 64, 2>) > 0, "the type is formed");

} // namespace cf
