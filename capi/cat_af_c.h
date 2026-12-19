/* @file cat_af_c.h
 * @brief cat-af's C ABI: its manifest's entries as C functions under the prefix cat_af_c_, by
 * catenae's machinery (catenae's capi/catenae_c_entries.h), for its notebooks and any C caller.
 *
 * Copyright 2026 Timothy Place
 *
 * Its statuses and layouts are catenae's (catenae_c_abi.h), and so is what each kind of row
 * exports (catenae's capi/catenae_c.h); a caller sizes an entry's storage with
 * CATENAE_C_STORAGE(cat_af_c_, name, part, var).
 */
#ifndef CAT_AF_CAPI_CAT_AF_C_H
#define CAT_AF_CAPI_CAT_AF_C_H

#include "cat_af_manifest.h"
#include "catenae_c_abi.h"

#define CATENAE_C_PREFIX cat_af_c_
#define CATENAE_C_THIS_MANIFEST CAT_AF_C_MANIFEST
#include "catenae_c_entries.h"
#undef CATENAE_C_THIS_MANIFEST
#undef CATENAE_C_PREFIX

#endif // CAT_AF_CAPI_CAT_AF_C_H
