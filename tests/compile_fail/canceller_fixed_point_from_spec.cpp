// Copyright 2026 Timothy Place
//
// from_spec() at q31: a fixed-point canceller is not designed.
// @relation(CAF-CANCELLER-018, scope=line)
// Expect: a fixed-point canceller is not designed

#include "cat_af/canceller_design.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    using format = float;
#else
    using format = catenae::q31;
#endif
    using design = cat_af::canceller_design<format, 1, 1, 64>;

    inline bool made(const design::spec_type& s) {
        return design::from_spec(s).has_value();
    }

} // namespace cf
