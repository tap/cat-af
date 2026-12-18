// Copyright 2026 Timothy Place
//
// A residual suppressor whose analysis segment passes its window's table.
// @relation(CAF-RESIDUAL-SUPPRESSOR-012, scope=line)
// Expect: a residual suppressor's analysis segment is at most 8192 frames

#include "cat_af/residual_suppressor.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_hops = 4;
#else
    constexpr std::size_t k_hops = 16;
#endif

    static_assert(sizeof(cat_af::residual_suppressor<float, 1, 1, 1024, k_hops>) > 0, "the type is formed");

} // namespace cf
