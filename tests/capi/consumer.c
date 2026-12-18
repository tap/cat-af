/* Copyright 2026 Timothy Place
 *
 * A C11 consumer of cat-af's C ABI: the header compiles as C, catenae's storage macro sizes static
 * storage under cat-af's prefix, one entry runs and an event is sent to it between calls.
 * capi.AC11ConsumerRunsAnEntry passes when it prints its line. */
#include <stdio.h>
#include <string.h>

#include "cat_af_c.h"

static CATENAE_C_STORAGE(cat_af_c_, feedback, configuration, s_configuration);
static CATENAE_C_STORAGE(cat_af_c_, feedback, state, s_state);
static CATENAE_C_STORAGE(cat_af_c_, feedback, workspace, s_workspace);

int main(void) {
    catenae_c_layout layout;
    float            in[64];
    float            out[64];
    float            guard[13];
    size_t           written = 0;
    int              ok      = 1;
    int              call    = 0;
    int              i       = 0;
    unsigned         seed    = 1u;

    cat_af_c_feedback_layout(&layout);
    ok = ok && layout.configuration_size <= sizeof s_configuration && layout.state_size <= sizeof s_state
         && layout.workspace_size <= sizeof s_workspace;
    ok = ok && cat_af_c_feedback_configuration_copy(s_configuration, layout.configuration_size) == CATENAE_C_OK;
    ok = ok && cat_af_c_feedback_set_gain(s_configuration, layout.configuration_size, 0.25f) == CATENAE_C_OK;
    ok = ok
         && cat_af_c_feedback_init(s_configuration, layout.configuration_size, s_state, layout.state_size)
                == CATENAE_C_OK;
    ok = ok
         && cat_af_c_feedback_begin_soundcheck(s_configuration, layout.configuration_size, s_state, layout.state_size)
                == CATENAE_C_OK;
    for (call = 0; call < 100 && ok; ++call) {
        for (i = 0; i < 64; ++i) {
            seed  = seed * 1664525u + 1013904223u;
            in[i] = (float)(seed >> 8) / 16777216.0f - 0.5f;
        }
        memset(out, 0, sizeof out);
        ok = ok
             && cat_af_c_feedback_process(s_configuration, layout.configuration_size, s_state, layout.state_size,
                                          s_workspace, layout.workspace_size, in, 64, out, 64, &written)
                    == CATENAE_C_OK;
        ok = ok && written == 64;
    }
    ok = ok
         && cat_af_c_feedback_end_soundcheck(s_configuration, layout.configuration_size, s_state, layout.state_size)
                == CATENAE_C_OK;
    ok = ok
         && cat_af_c_feedback_guard(s_configuration, layout.configuration_size, s_state, layout.state_size, guard, 13)
                == CATENAE_C_OK;
    ok = ok && guard[9] > 0.0f && guard[12] == 0.0f; /* the soundcheck sampled hops, and has ended */
    ok = ok && cat_af_c_functions() > cat_af_c_entries();
    printf("%s, %u entries, %u functions\n", cat_af_c_build(), (unsigned)cat_af_c_entries(),
           (unsigned)cat_af_c_functions());
    printf("CAT_AF_C_CONSUMER ok=%d\n", ok);
    return ok ? 0 : 1;
}
