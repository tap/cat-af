// Copyright 2026 Timothy Place
//
// half_wave_decorrelator in a fixed format: q31.
// @relation(CAF-HALF-WAVE-DECORRELATOR-003, scope=line)
// Expect: cat_af: half_wave_decorrelator takes float or double

#include "cat_af/half_wave_decorrelator.h"

#ifdef CATENAE_CF_CONTROL
static_assert(catenae::stage_traits<cat_af::half_wave_decorrelator<double, 2>>::opted_in, "double");
#else
static_assert(catenae::stage_traits<cat_af::half_wave_decorrelator<catenae::q31, 2>>::opted_in, "q31");
#endif
