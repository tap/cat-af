// Copyright 2026 Timothy Place
//
// A canceller at q31 is a type whose contract holds; its reset, the first of its arithmetic, does
// not compile.
// @relation(CAF-CANCELLER-018, scope=line)
// Expect: a canceller's arithmetic is float or double

#include "cat_af/canceller.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    using format = float;
#else
    using format = catenae::q31;
#endif
    using stage = cat_af::canceller<format, 1, 1, 64, 2>;

    inline void reset(const stage& c, stage::state& st) {
        c.reset(st);
    }

} // namespace cf
