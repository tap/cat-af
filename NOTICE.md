# Notices

cat-af has no license yet: it is chosen when catenae's is, and until then there is no license
file and no SPDX line.

cat-af starts fresh and carries no history. This file records every file carried into it and the
commit it came from:

- from catenae (`tap/catenae`), the branch `AEC` at
  `4a3c42dd94856c0777ff2226e7fb28975a8a3cd6`, where the cancellers were written;
- and, through those files, from MuTap (`tap/MuTap`) at `c6ce7a7`, whose echo and feedback
  cancellers they carry, as catenae's `NOTICE.md` at that commit records file by file.

## Sources

| Source | Commit | License there |
|---|---|---|
| catenae (`tap/catenae`), the branch `AEC` | `4a3c42dd94856c0777ff2226e7fb28975a8a3cd6` (2026-12-18), the merge of its pull request 139 | none chosen |
| catenae (`tap/catenae`), at the pin | the commit `catenae.pin` names, for the few files written here from catenae's | none chosen |
| MuTap (`tap/MuTap`) | `c6ce7a7f6c10e269fde1d65cb0a9afcaf2461be7` (2026-10-14), through the files moved from `AEC` | MIT, below |

## Moved from catenae's `AEC` at `4a3c42d`

The cancellers were written in catenae, on the branch `AEC`, and move here once: `AEC` does not
merge into catenae's `main` and stays as the record (catenae's `PLAN.md`, its D71). These 197 files
are cat-af's own from this commit, edited by hand from here on: the seed moved 182, and the pages
and probes (`PLAN.md`'s AF2) the C ABI's two sections and its manifest's, the two notebooks and
their five figures, the three probes, and the guide's pages Echo and Feedback.

| In cat-af | From catenae at `4a3c42d` |
|---|---|
| `bench/icount/canceller_main.cpp` | the same path |
| `bench/icount/cancellers_main.cpp` | the same path |
| `bench/probe/canceller_probe.cpp` | the same path |
| `bench/probe/echo_probe.cpp` | the same path |
| `bench/probe/feedback_probe.cpp` | the same path |
| `capi/cat_af_manifest.h` | `capi/catenae_manifest.h`, its sections `CATENAE_C_ECHO` and `CATENAE_C_FEEDBACK` |
| `capi/echo.cpp` | the same path |
| `capi/feedback.cpp` | the same path |
| `docs/audits/2026-12-08-cancellers-design-response.md` | the same path |
| `docs/audits/2026-12-08-cancellers-design.md` | the same path |
| `docs/audits/2026-12-16-joint-update-design-response.md` | the same path |
| `docs/audits/2026-12-16-joint-update-design.md` | the same path |
| `docs/design/cancellers.md` | the same path |
| `docs/design/joint_update.md` | the same path |
| `examples/echo.cpp` | the same path |
| `examples/echo.h` | the same path |
| `examples/echo_tables.h` | the same path |
| `examples/feedback.cpp` | the same path |
| `examples/feedback.h` | the same path |
| `examples/feedback_tables.h` | the same path |
| `guide/src/figures/echo/convergence.svg`, `double_talk.svg`, `g168_adapted.svg` | the same paths |
| `guide/src/echo.md` | the same path |
| `guide/src/feedback.md` | the same path |
| `guide/src/figures/feedback/loop.svg`, `scoreboard.svg` | the same paths |
| `include/cat_af/canceller.h` | `include/catenae/canceller.h` |
| `include/cat_af/canceller_design.h` | `include/catenae/canceller_design.h` |
| `include/cat_af/detail/canceller_kernel.h` | `include/catenae/detail/canceller_kernel.h` |
| `include/cat_af/detail/pitch_search.h` | `include/catenae/detail/pitch_search.h` |
| `include/cat_af/detail/prewhitening_kernel.h` | `include/catenae/detail/prewhitening_kernel.h` |
| `include/cat_af/detail/suppressor_kernel.h` | `include/catenae/detail/suppressor_kernel.h` |
| `include/cat_af/feedback_loop.h` | `include/catenae/feedback_loop.h` |
| `include/cat_af/half_wave_decorrelator.h` | `include/catenae/half_wave_decorrelator.h` |
| `include/cat_af/howl_detector.h` | `include/catenae/howl_detector.h` |
| `include/cat_af/howl_guard.h` | `include/catenae/howl_guard.h` |
| `include/cat_af/residual_suppressor.h` | `include/catenae/residual_suppressor.h` |
| `include/cat_af/residual_suppressor_design.h` | `include/catenae/residual_suppressor_design.h` |
| `notebooks/echo.ipynb` | the same path |
| `notebooks/feedback.ipynb` | the same path |
| `requirements/canceller.sdoc` | the same path |
| `requirements/canceller_design.sdoc` | the same path |
| `requirements/feedback_loop.sdoc` | the same path |
| `requirements/half_wave_decorrelator.sdoc` | the same path |
| `requirements/howl_detector.sdoc` | the same path |
| `requirements/howl_guard.sdoc` | the same path |
| `requirements/prewhitening_kernel.sdoc` | the same path |
| `requirements/residual_suppressor.sdoc` | the same path |
| `requirements/residual_suppressor_design.sdoc` | the same path |
| `src/canceller.cpp` | the same path |
| `src/canceller_design.cpp` | the same path |
| `src/howl_detector.cpp` | the same path |
| `src/prewhitening.cpp` | the same path |
| `src/residual_suppressor.cpp` | the same path |
| `src/residual_suppressor_design.cpp` | the same path |
| `tests/compile_fail/canceller_coupled_three_references.cpp` | the same path |
| `tests/compile_fail/canceller_fixed_point_from_spec.cpp` | the same path |
| `tests/compile_fail/canceller_fixed_point_reset.cpp` | the same path |
| `tests/compile_fail/canceller_guard_coupled.cpp` | the same path |
| `tests/compile_fail/canceller_guard_hop.cpp` | the same path |
| `tests/compile_fail/canceller_guard_microphones.cpp` | the same path |
| `tests/compile_fail/canceller_guard_nlms.cpp` | the same path |
| `tests/compile_fail/canceller_guard_no_shadow.cpp` | the same path |
| `tests/compile_fail/canceller_hop_not_power_of_two.cpp` | the same path |
| `tests/compile_fail/canceller_no_microphone.cpp` | the same path |
| `tests/compile_fail/canceller_no_partition.cpp` | the same path |
| `tests/compile_fail/canceller_shadow_longer.cpp` | the same path |
| `tests/compile_fail/canceller_table_rejected.cpp` | the same path |
| `tests/compile_fail/canceller_unknown_core.cpp` | the same path |
| `tests/compile_fail/control_in_feedback_loop.cpp` | the same path |
| `tests/compile_fail/half_wave_decorrelator_format.cpp` | the same path |
| `tests/compile_fail/residual_suppressor_fixed_point_from_spec.cpp` | the same path |
| `tests/compile_fail/residual_suppressor_fixed_point_reset.cpp` | the same path |
| `tests/compile_fail/residual_suppressor_hop_not_power_of_two.cpp` | the same path |
| `tests/compile_fail/residual_suppressor_no_microphone.cpp` | the same path |
| `tests/compile_fail/residual_suppressor_segment_too_long.cpp` | the same path |
| `tests/compile_fail/residual_suppressor_table_rejected.cpp` | the same path |
| `tests/fixtures/rooms/rir_cabin.h` | the same path |
| `tests/fixtures/rooms/rir_hall.h` | the same path |
| `tests/fixtures/rooms/rir_rehearsal.h` | the same path |
| `tests/fixtures/rooms/rir_studio.h` | the same path |
| `tests/support/canceller_fingerprints.h` | the same path |
| `tests/support/cancellers/battery.h` | the same path |
| `tests/support/cancellers/closed_loop.h` | the same path |
| `tests/support/cancellers/dattorro_plate.h` | the same path |
| `tests/support/cancellers/direct_pitch.h` | the same path |
| `tests/support/cancellers/echo_scenario.h` | the same path |
| `tests/support/cancellers/feeds_loop.h` | the same path |
| `tests/support/cancellers/fingerprint_corpus.h` | the same path |
| `tests/support/cancellers/guard_loop.h` | the same path |
| `tests/support/cancellers/guard_runs.h` | the same path |
| `tests/support/cancellers/howl_detector.h` | the same path |
| `tests/support/cancellers/howl_materials.h` | the same path |
| `tests/support/cancellers/howl_runs.h` | the same path |
| `tests/support/cancellers/itu_chain.h` | the same path |
| `tests/support/cancellers/itu_levels.h` | the same path |
| `tests/support/cancellers/itu_signals.h` | the same path |
| `tests/support/cancellers/loop_battery.h` | the same path |
| `tests/support/cancellers/loudspeaker_band.h` | the same path |
| `tests/support/cancellers/masking.h` | `tests/support/catenae_test/masking.h` |
| `tests/support/cancellers/portable_random.h` | the same path |
| `tests/support/cancellers/reverb_rig.h` | the same path |
| `tests/support/cancellers/rooms.h` | the same path |
| `tests/test_canceller.cpp` | the same path |
| `tests/test_canceller_adaptation_loop.cpp` | the same path |
| `tests/test_canceller_closed_loop.cpp` | the same path |
| `tests/test_canceller_coupled.cpp` | the same path |
| `tests/test_canceller_decorrelation.cpp` | the same path |
| `tests/test_canceller_design.cpp` | the same path |
| `tests/test_canceller_echo.cpp` | the same path |
| `tests/test_canceller_kalman_loop.cpp` | the same path |
| `tests/test_canceller_nlms.cpp` | the same path |
| `tests/test_canceller_pem.cpp` | the same path |
| `tests/test_canceller_preset.cpp` | the same path |
| `tests/test_canceller_prewhitening.cpp` | the same path |
| `tests/test_canceller_references.cpp` | the same path |
| `tests/test_canceller_rooms.cpp` | the same path |
| `tests/test_echo_example.cpp` | the same path |
| `tests/test_feedback_example.cpp` | the same path |
| `tests/test_feedback_feeds.cpp` | the same path |
| `tests/test_feedback_loop.cpp` | the same path |
| `tests/test_feedback_pauses.cpp` | the same path |
| `tests/test_g168.cpp` | the same path |
| `tests/test_half_wave_decorrelator.cpp` | the same path |
| `tests/test_howl_detector.cpp` | the same path |
| `tests/test_howl_guard.cpp` | the same path |
| `tests/test_howl_guard_loop.cpp` | the same path |
| `tests/test_howl_guard_statistics.cpp` | the same path |
| `tests/test_itu_doubletalk.cpp` | the same path |
| `tests/test_itu_dynamics.cpp` | the same path |
| `tests/test_itu_echo.cpp` | the same path |
| `tests/test_itu_float.cpp` | the same path |
| `tests/test_itu_signals.cpp` | the same path |
| `tests/test_prewhitening.cpp` | the same path |
| `tests/test_residual_suppressor.cpp` | the same path |
| `tests/test_residual_suppressor_design.cpp` | the same path |
| `tests/test_reverb_plate.cpp` | the same path |
| `tests/test_suppressor_chain.cpp` | the same path |
| `tools/fixtures/make_rooms.py` | the same path |
| `tools/fixtures/requirements.txt` | the same path |
| `docs/sketches/cancellers/`, 56 files | the same paths |

What the move changed, by one script run once and by hand after it:

- **Names.** The library is in `cat_af::`, opened by `CAT_AF_BEGIN_NAMESPACE` (and the FFT's pair,
  `CAT_AF_BEGIN_FFT_NAMESPACE`, inside it), each name of catenae's it uses written `catenae::`, each
  specialisation of a trait of catenae's moved into `namespace catenae` after cat-af's closes, each
  message `"cat_af: ..."`, each guard `CAT_AF_<PATH>_<FILE>_H`, each macro of its own `CAT_AF_`.
  The batteries' and the rooms' namespace is `cat_af_test`; a test names `cat_af::` and
  `cat_af::detail` for the cancellers' own and `catenae::` for the rest.
- **catenae's public surface alone.** What the cancellers reached for privately in catenae is public
  there since catenae's pull request 143 (its `PLAN.md`, D71): the generators' `xorshift`, the
  check code `argument_out_of_range`, the FFT back ends' word `CATENAE_FFT_NAMESPACE` and the
  controlled filter's tangent `svf_fit_g`. The rest is written here: the howl detector's two counts
  of fraction bits, held to catenae's `one_q7_24` and `one_q4_27` by assertions, and the guard's
  detection of a detector's hop. No bit of any output moved.
- **The requirements are `CAF-`**, their numbers kept; a test that cites a requirement of catenae's
  keeps its `CAT-`.
- **The images are `cat_af_tests_`**, the workloads `cat_af_icount_`, the examples
  `cat_af_example_`, each test of an image registered as in catenae.
- **The C ABI is cat-af's**, under the prefix `cat_af_c_`: the sections are its manifest's
  `CAT_AF_C_ECHO` and `CAT_AF_C_FEEDBACK`, their rows as they were, and each definitions file
  defines its section under that prefix. The notebooks load it through `cat_af_py.py`, read the
  battery's headers from this tree, and cite `CAF-`; what they print and draw is what they printed
  and drew there, but for the build's line, which names cat-af.
- **The guide's pages Echo and Feedback are cat-af's**, their steps, listings, figures and numbers as
  they were: the library that says the thing is cat-af, the commands build over catenae at the pin,
  the examples print `CAT_AF_EXAMPLE_DONE`, a link to a page of catenae's is absolute, and a
  requirement of the cancellers' is `CAF-`.
- **The design documents, audits and sketches keep their words**, as catenae's rule keeps a
  design's: they say `catenae/canceller.h` where the header was when they were written.

## Carried from MuTap at `c6ce7a7`

The canceller's arithmetic is MuTap's, expression for expression, so that its bits are MuTap's
where its numbers are; its structure as a stage, its design and its readings were written in
catenae (`docs/design/cancellers.md`). The rows are catenae's `NOTICE.md` at `4a3c42d`, each path
the file's here and the third column as it was written there, where *catenae's* names the library
the files were written in; the rows of `frequency_shifter`, which stays in catenae, are catenae's.
The oracle in `docs/sketches/cancellers/oracle/` is throwaway evidence that compiles against a MuTap
checkout and copies nothing from it.

| Here | There | What changed |
|---|---|---|
| `include/cat_af/canceller.h`, `include/cat_af/detail/canceller_kernel.h`, `src/canceller.cpp` | `include/mutap/fd_kalman.h` (`partitioned_fdkf`: the prediction, the gain, the update, the gradient constraint, the near-end spectrum, the transient floor, the novelty discount, the decay prior, the narrowband guard, `reinflate_uncertainty`), `include/mutap/postfilter.h` (the chain's receive tracker, latch, drop rescue and shadow comparator) | A stage over catenae's transforms, its spectra MuTap's convention (the conjugate of catenae's, the imaginary parts negated at each transform); `Refs` references and `Mics` microphones in one stage, the references' ring shared, each reference's novelty discount its own and the narrowband guard on their power summed bin by bin; the latch and the rescues read the canceller's own explained ratio on its block, where MuTap's chain read its suppressor's on an eight-block window; the shadow is held when the design does not adapt; nothing resets itself, and a non-finite block is flagged |
| `include/cat_af/canceller.h`, `include/cat_af/detail/canceller_kernel.h`, `src/canceller.cpp` (the `nlms` core) | `include/mutap/fdaf.h` (`partitioned_fdaf`: the regressor power and its smoothing, the relative regularization, the update, the gradient constraint, the IPC and its correction for chance, the step scaled by it, the freeze threshold and the transient gate) | The same stage's second core, over the shared ring; the normalizer and the chance level summed over every reference's partitions; the IPC and the transient gate read per microphone; a held block keeps the IPC's statistics going, as MuTap's does |
| `include/cat_af/canceller_design.h`, `src/canceller_design.cpp` | `include/mutap/postfilter.h` (`aec_chain_preset`), `include/mutap/fd_kalman.h` (`validated()`), `include/mutap/fdaf.h` (its configuration's defaults and `validated()`) | A spec in physical units at a calibration hop and a design in blocks, made in the stage's own type; each refusal a status; NLMS's two smoothings given at a calibration hop and rescaled to the block as the Kalman core's preset rescales its own |
| `include/cat_af/detail/prewhitening_kernel.h`, `src/prewhitening.cpp`, `include/cat_af/canceller.h` (its prewhitening) | `include/mutap/lpc.h` (the autocorrelation, `levinson_durbin` and its guards, `lpc_predictor`, `speech_predictor`'s pitch search and long-term predictor, `warped_lpc_predictor`'s warped autocorrelation and tapped allpass chain), `include/mutap/pem_afc.h` (the raw pair cancelled, the model fitted to the residual's window, the core adapted on the whitened pair) | Compiled in the core in `float` and `double`, a test MuTap makes in `double` made in the function's own type; the model fitted into the workspace each block a microphone adapts; each microphone's model, histories and prewhitened ring its own; no rescue with prewhitening. Since the design's 12.8 the pitch search is catenae's own (`include/cat_af/detail/pitch_search.h`): the cross term by transforms, the powers by prefix and suffix sums, its choice MuTap's |
| `include/cat_af/canceller_design.h`, `src/canceller_design.cpp` (the prewhitening's spec and the feedback preset) | `include/mutap/lpc.h` (each predictor's configuration and its defaults), `include/mutap/afc_preset.h` (`pem_afc_preset`) | A spec in hertz and seconds taken to frames at the rate and the block, the window's slack 64 units in the last place of its count where MuTap's is 1e-9 of a block; the preset's calibration hop the block |
| `include/cat_af/howl_guard.h` | `include/mutap/howl_guard.h` (`howl_guard`: the policy, arming, the declaration, the duck, the release, the strikes, the latch, the timeout and the cap, the restart, the attribution among microphones, the bus gain, the soundcheck's histograms and suggestions), `include/mutap/watchdog.h` (the non-finite residual's restart) | Held in a canceller's design and run in its block; its decibel comparisons made on linear values and its gains ramped through catenae's log2 and exp2, so no maths library enters; the detector a template parameter; a threshold set between blocks counted per microphone |
| `include/cat_af/canceller.h`, `include/cat_af/canceller_design.h` (the guard's parts) | `include/mutap/pem_afc.h` (the shadow comparator, `shadow_residual_ratio()`, and the uncertainty ratio its guard reads) | The shadow a second Kalman filter of `ShadowPartitions` partitions inside the canceller, its smoothing per block; the guard's events forwarded by the canceller; the guard's design inside the canceller's, a guarded canceller exempt from a configuration's 512 bytes |
| `include/cat_af/feedback_loop.h` | `include/mutap/afc_chain.h` (`afc_chain`: the reference ring, its delay, the canceller's run, the forward stage's, the bus gain, the aux mix, the open loop) | A stage holding the canceller and a `Forward` chain by value, frame-synchronous through a FIFO of B - 1 frames; the delay in seconds taken to frames by `from_spec()`; the loop period written into the canceller's design; the open loop's references given to `Forward` as silence |
| `include/cat_af/howl_detector.h`, `src/howl_detector.cpp` | `include/mutap/howl_detector.h` (`howl_detector`: the spec's defaults and checks, the resonator bank behind its bias and its envelopes, the levels, the prominence over the others' mean, the ring of line levels and its least-squares slope, the rise integrated and taken up from a neighbour, the programme level, the ceiling and the level catch, the hold and the confidence) | An analyzer over `Ch` channels, its hop and its ring's length template parameters; the coefficients computed at reset by `octaves_to_frequency`'s quotient and the state-variable filter's tangent, not the maths library; a level in decibels by catenae's log2 and every threshold in decibels compared as its ratio, the power linear; the harmonic readouts not carried; a linearity below 0 refused |
| `include/cat_af/residual_suppressor.h`, `include/cat_af/detail/suppressor_kernel.h`, `src/residual_suppressor.cpp` | `include/mutap/postfilter.h` (`residual_suppressor`: the segments and their spectra, the smoothed powers and cross-spectrum, the coherence and the learned leakage, the Wiener gain with its floor, attack, release and snap, the low band's cap and its certification, the minimum statistics, the comfort noise; `aec_chain`: the receive guard, its floor and its latch) | A segmented stage behind the canceller, reading its residuals and estimates beside its references; each microphone's state its own, its noise `noise`'s draw started from the design's seed as `noise` starts a channel's, and its window catenae's periodic Hann, where MuTap's were its own scaling of xorshift's word and its symmetric Hann (`docs/design/cancellers.md` 12.8); the guard latched on the suppressor's own explained ratio, apart from the canceller's latch; the chain's reset when a stage's watchdog trips not carried, a non-finite hop flagged |
| `include/cat_af/residual_suppressor_design.h`, `src/residual_suppressor_design.cpp` | `include/mutap/postfilter.h` (the configuration's defaults and `validated()`, `aec_chain_preset`'s suppressor) | A spec in hertz and seconds taken to hops at the rate, the echo preset at a calibration hop; MuTap's symmetric Hann, carried as a table at first, replaced by catenae's periodic Hann (`docs/design/cancellers.md` 12.8) |
| `tests/test_canceller.cpp` (`ConvergesOnWhiteNoiseIdentification`, `TracksAbruptPathChange`, `G168PathChangeWithoutTheSuppressor`) | `tests/test_fd_kalman.cpp`, `tests/test_g168.cpp` | The scenes and their thresholds on catenae's canceller, in `float` as well as `double`; G.168's path change without the suppressor, its rescue the canceller's own, is new |
| `tests/test_canceller_nlms.cpp`, `tests/test_canceller_design.cpp` (the NLMS core's) | `tests/test_fdaf.cpp`, `tests/test_adaptation_control.cpp`, `tests/test_fd_kalman.cpp` (`BeatsNlmsSpeedDepthTradeoffInNoise`) | The scenes and their thresholds, each with the number catenae measures; the step of 0.1 that MuTap's header quoted is measured and held; the IPC over a silent second reference is new |
| `tests/test_prewhitening.cpp`, `tests/test_canceller_prewhitening.cpp` | `tests/test_lpc.cpp`, `tests/test_pem_afc.cpp` (the stage's own) | The kernel's scenes and thresholds in both formats; blocks of 7 and 13 against the stream at once, and the prewhitened stage's contracts, are new; so are the pitch search's criteria against the direct sums (the design's 12.8) |
| `tests/support/cancellers/direct_pitch.h` | `include/mutap/lpc.h` (`speech_predictor`'s pitch search) | The direct sums at every lag, kept as the oracle of the search by transform; each lag's three sums and the choice expression for expression |
| `tests/test_canceller_closed_loop.cpp`, `test_canceller_pem.cpp`, `test_canceller_adaptation_loop.cpp`, `test_canceller_kalman_loop.cpp`, `test_canceller_rooms.cpp` | `tests/test_closed_loop.cpp`, `tests/test_pem_afc.cpp`, `tests/test_adaptation_control.cpp`, `tests/test_fd_kalman.cpp` (its closed-loop rows), `tests/test_rir_fixtures.cpp` | The scenes, their seed sets and thresholds, each claim a median in the claims images and one set in the canceller's; the regularization set by set, the warped predictor without the IPC's scaling, the gated loop's count, the ungated burst's excursion and the floor's cost, which MuTap recorded and did not hold, are held |
| `tests/test_canceller_echo.cpp`, `tests/test_canceller_preset.cpp` | `tests/test_aec.cpp`, `tests/test_afc_preset.cpp` | The open loop's scenes and thresholds and the preset's checks, against `from_spec()` and `from_table()` |
| `tests/test_residual_suppressor.cpp` | `tests/fingerprints/linux-gcc.txt` (its `postfilter` and `aec_chain` lines) | MuTap's two lines matched as pins, then pins of catenae's own once its window and noise replaced MuTap's; the stage's contract, its latency, tail, guard, microphones and readings are new |
| `tests/test_suppressor_chain.cpp` | `tests/test_postfilter.cpp` (its chain's rows) | The scenes and their bounds on the canceller into the suppressor, each message quoting MuTap's comment and what MuTap's code prints here; its rows of the configuration's refusals, the preset's policy and its noexcept the designs' and the stage contract's tests |
| `tests/test_itu_signals.cpp`, `test_itu_echo.cpp`, `test_itu_doubletalk.cpp`, `test_itu_dynamics.cpp`, `test_g168.cpp` | the same names | Each row's scene and gates, a canary at 16 kHz and a claim at 48 and 16; each row prints what it measures; the rescue's lifts counted, held at none where nothing changes and printed in the CSS's double talk; four gates on two of G.168's rows moved within its clauses, the rescue reading the canceller's own ratio; the canceller's latch and the suppressor's timed apart |
| `tests/test_itu_float.cpp` | `tests/test_float32.cpp` | Its rows on the chain in `float`; the learned chain's row not carried; the guard's policy row a test that the guard holds the filter on a tone |
| `tests/test_howl_detector.cpp` | `tests/test_howl_detector.cpp` | MuTap's scenes on the analyzer beside MuTap's detector carried in the battery, each verdict at its hop; the signals as streams; the harmonic readouts' row not carried; the channels, the resonators' coefficients, the table and the level path's row are new |
| `tests/test_feedback_loop.cpp` | `tests/test_afc_chain.cpp`, `tests/test_two_mic.cpp` | The loop's rows over `feedback_loop`, its output delay a `delay` in `Forward` and a detached stage dropped, since `Forward` is a type; the two closed-loop rows a canary and a claim over five sets; of the two microphones' rows the one microphone's open loop against the closed-loop simulation and the dry limit in `double` on the hosts, the smoke through leakage a canary and a claim; the loop's own contracts are new |
| `tests/test_howl_guard.cpp`, `tests/test_howl_guard_statistics.cpp` | `tests/test_howl_guard.cpp`, `tests/test_convergence_stats.cpp` | The guard's scenes and their tick counts, unchanged under the linear comparisons; a policy out of range refused where MuTap clamps it; the statistics' scenes a canary and a claim over MuTap's seeds, the shadow's NLMS half dropped since a guard is the Kalman core's alone; the watchdog's row, the events at a split and the guarded canceller's contracts are new |
| `tests/test_howl_guard_loop.cpp` | `tests/test_howl_guard_host.cpp` | Its rows from `ColdStartWithBackingTrack` on, each a canary and a claim over MuTap's seed sets; the loop period 448 frames where MuTap's detector read 480; the shifted rows behind the library's `frequency_shifter`, and its sweeps are not built |
| `tests/test_reverb_plate.cpp` | `tests/test_reverb_mix.cpp`, `tests/test_reverb_stage.cpp`, `tests/test_howl_guard_host.cpp` (`BusStageCutsTheReverbRing`) | The mix's rows over the composed mix; the plate's rows re-pinned for the battery's plate, which is Dattorro's paper and not MuTap's FAUST plates; the bus row the guard's bus gain; the shift's rows over the library's `frequency_shifter`, the dry-only shift a `parallel` of it and the plate |
| `tests/test_canceller_decorrelation.cpp` | `tests/test_afc_decorrelation.cpp` | The held note's rows at 2.7 ms and at 10 ms behind the library's `frequency_shifter`, each a canary and a claim over MuTap's five sets; the shifter's own two rows measured by its battery; the rows its sweep alone runs not carried |
| `tests/support/cancellers/fingerprint_corpus.h`, `tests/support/canceller_fingerprints.h` | `tests/fingerprint_harness.cpp`, `tests/fingerprints/linux-gcc.txt` | The corpus and its `fd_kalman`, `fdaf` and `pem_afc` lines; the narrowband, prior, smoothed NLMS and three prewhitened scenes are new, their lines printed through MuTap's classes |
| `tests/support/cancellers/echo_scenario.h`, `rooms.h`, `portable_random.h` | `tests/support/echo_scenario.h`, `rooms.h`, `portable_random.h`, `tests/test_fdaf.cpp` (`random_decaying_fir`), `tests/test_aec.cpp` (`run_aec`), `tests/support/two_mic_loop.h` (`leakage_path`, `near_end_at`) | The open-loop scenario over catenae's canceller, copied deep so that a stage holds its own state; the rooms and the band-limited path; the leakage between two singers |
| `tests/support/cancellers/howl_detector.h` | `include/mutap/howl_detector.h` (`howl_detector`: the resonator bank, the growth and its slope, the prominence, the ceiling, the level catch, the verdict) | MuTap's arithmetic in the battery's support, its maths library the test's, the oracle the library's detector is paired with, each verdict at its hop; the loop period set by `with_loop_period()` |
| `tests/support/cancellers/guard_loop.h`, `guard_runs.h`, `howl_materials.h`, `howl_runs.h`, `reverb_rig.h` | `tests/support/guard_loop.h`, `guard_runs.h`, `howl_materials.h`, `howl_runs.h`, `reverb_rig.h`, `karaoke_asg.h` (the convergence and the bisection) | The loop built of `feedback_loop`, the room driven B - 1 frames sooner so the round trip is MuTap's; the exact limit on a transform of 2^20 points (2^15 under QEMU) where MuTap's was larger; the near ends as streams, the same bits as MuTap's vectors; the FAUST plates and their baselines dropped; a loop by hand beside the stage, for the run without the bus gain; the shift the library's `frequency_shifter`, where MuTap's harness had its own |
| `tests/support/cancellers/closed_loop.h`, `loudspeaker_band.h`, `loop_battery.h` | `tests/support/closed_loop.h`, `loudspeaker_band.h`, `tests/test_closed_loop.cpp` and `tests/test_pem_afc.cpp` (their helpers) | The loop around a bare canceller, its probe and its bisection, in MuTap's order; the helpers the claims share in one header |
| `tests/support/cancellers/itu_signals.h`, `itu_levels.h`, `itu_chain.h` | `tests/support/itu_signals.h`, `itu_levels.h`, `window.h`, `itu_chain.h`, `tests/test_g168.cpp` | Their signals, meters and chain, in MuTap's order; the composite source signal converted a period at a time, within 4.6e-6 of the stream converted whole (the battery's `CssByPeriodIsTheStreamConvertedWhole`) |
| `tests/fixtures/rooms/rir_cabin.h`, `rir_studio.h`, `rir_hall.h`, `rir_rehearsal.h` | `tests/fixtures/rir_cabin.h`, `rir_studio.h`, `rir_hall.h`, `rir_rehearsal.h` | MuTap's values, text for text, in catenae's namespace and form |
| `notebooks/feedback.ipynb` | `notebooks/afc_demo.ipynb` (its sections, its generators of rooms and material, its closed loop and its bisection) | Written again over catenae's C ABI and measured again in `float`, each figure asserted; the example's loop and the talker who pauses catenae's |
| `notebooks/echo.ipynb` | `notebooks/itu_compliance.ipynb`, `tools/notebook/itu_dump.cpp` (its sections, scenes and rows) | Written again over catenae's C ABI, the scenes, signals and meters in numpy from the battery's carried `itu_signals.h`, `itu_levels.h` and `itu_chain.h`, measured again in `float`; the example's call catenae's |
| `bench/icount/cancellers_main.cpp` | `bench/icount/icount_main.cpp` (its corpus and its scenarios' shapes) | MuTap's corpus, its far end, echo and near end, over catenae's stages and the examples' designs; the scenarios catenae's, one binary each, on catenae's keys |
| `tools/fixtures/make_rooms.py`, `tools/fixtures/requirements.txt` | `tools/fixtures/make_rir_fixtures.py`, `tools/fixtures/requirements.txt` | Its rooms and their conditioning unchanged, its output in catenae's form; it writes the committed floats for three rooms and all but one, 2 units in the last place apart, for the rehearsal room |


## Written here from catenae's

These are cat-af's own files, written for the move, that take something of catenae's at the pin.

| In cat-af | What it takes, from catenae at the pin |
|---|---|
| `tests/fixtures/cat_af_fixtures/segmented.h` | catenae's fixture `segmented_stage` (`tests/fixtures/catenae_fixtures/stages.h`), copied whole into its own namespace: the loop's battery puts a segmented stage in its forward chain, and catenae's fixtures are its own. |
| `tests/fixtures/cat_af_fixtures/controlled.h` | One stage of catenae's fixture `catenae_fixtures::swept` (`tests/fixtures/catenae_fixtures/controlled.h`), as catedyn writes it again, for the compile-fail case `control_in_feedback_loop`. |
| `tests/support/cancellers/analyzer_runs.h` | catenae's `results_of` (`tests/analyzer_support.h`), copied whole: the howl detector's battery takes an analyzer's results under splits. |
| `tests/link/calls_designer.cpp` and the link cases in `tests/CMakeLists.txt` | The pattern of catenae's `tests/consumer/` and of catedyn's: an object at each level linked into a probe at each level. |
| `CMakeLists.txt`, `cmake/cat_af_catenae.cmake`, `tests/CMakeLists.txt`, `examples/CMakeLists.txt`, `bench/CMakeLists.txt` | catedyn's build over catenae at a pin, and the images, claims, examples and rows of catenae's at `4a3c42d` that were the cancellers'. |
| `scripts/fetch_catenae.sh`, `workshop.toml`, `include/cat_af/namespace.h` | catedyn's, with cat-af's names. |
| `.github/workflows/ci.yml`, `.github/workflows/bench.yml` | catedyn's legs and keys, their install steps and pins, from catenae's workflows; the claims job from catenae's `ci.yml` at `4a3c42d`. |
| `.clang-format`, `.clang-tidy`, `.gitignore`, `requirements/catenae.sgra` | catenae's, copied whole. |
| `capi/cat_af_c.h`, `capi/CMakeLists.txt`, `capi/exports.map`, `notebooks/cat_af_py.py` | catedyn's C ABI and bridge, with cat-af's names: catenae's `capi/catenae_c.cpp` compiled for this manifest, and its bridge `notebooks/catenae_py.py` loading the shared target under the prefix. |
| `tests/capi/test_capi.cpp`, `tests/capi/consumer.c` | catenae's C ABI battery and C11 consumer (`tests/capi/`) as catedyn writes them again: the manifest's counts and capacities, the export list, every entry against its chain bit for bit, the maker and the events against the stage's own. |
| `guide/book.toml`, `guide/theme/santafe.css`, `guide/theme/santafe.js`, `guide/src/SUMMARY.md`, `guide/src/about.md`, `guide/src/glossary.md`, `docs/Doxyfile`, `docs/reference.md`, `requirements/strictdoc_config.py`, `.github/workflows/docs.yml` | catedyn's site, with cat-af's names: catenae's theme copied whole, its guide's book, its reference's Doxygen and its requirements' StrictDoc, built by catenae's `scripts/build_site.sh` over this tree; the guide's About and Glossary pages after catedyn's. |
| `docs/glossary.md` | The rows of catenae's glossary (`docs/contracts/glossary.md`) at `4a3c42d` that were the cancellers', in catedyn's form, the guide's Glossary printing them. |

## The license of the carried files, as they had it there

MuTap:

```
MIT License

Copyright (c) 2026 MuTap contributors

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```
