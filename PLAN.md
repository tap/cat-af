# cat-af: the plan

cat-af is adaptive cancellation for audio, built on catenae: a canceller that learns the paths
from loudspeakers to microphones and takes their echo or their feedback away, the residual
suppressor behind it on a call, and the loop that closes a loudspeaker's feedback around a
canceller, with the guard that holds it from howling. Its stages were written in catenae on the
branch `AEC`, as the milestone CX, from MuTap's echo and feedback cancellers, and move here once
(catenae's decision D71); it is one of catenae's *companion libraries*, and like any library
built on catenae it meets catenae's public contracts and uses nothing private to it. This file
says what is decided for cat-af; catenae's `PLAN.md` says why it left, and `AEC`'s `PLAN.md` at
`4a3c42d` holds the cancellers' row as it was decided there, with its history.

## 1. Decisions

Each is the maintainer's, and settled.

| | Decision |
|---|---|
| A1 | **The line** (2026-12-18). The canceller and its design, the prewhitening and the howl guard it takes as policies, `residual_suppressor` and its design, `feedback_loop`, `howl_detector` and `half_wave_decorrelator` are here, with their kernels; `frequency_shifter` and its Hilbert pair stay in catenae, a stage any chain may want. |
| A2 | **Adaptive cancellation**, as `AEC`'s D70 decided it on 2026-12-10 and J13 amended it on 2026-12-16 (its design `docs/design/cancellers.md`, sections 2 and 14 the maintainer's choices, C1 to C18, O1 to O9, the audit's fourteen, P to V; the joint update's `docs/design/joint_update.md`, J1 to J17). `canceller<S, Refs, Mics, Hop, Partitions, Core, Prewhitening, Guard, ShadowPartitions>` cancels the paths from its reference channels to its microphone channels by a partitioned-block frequency-domain adaptive filter, its update rule (`kalman`, `coupled_kalman`, `nlms`), its near-end prewhitening and its howl guard policies; `residual_suppressor` follows it on the echo side; `feedback_loop<Canceller, Forward, MaxDelay, Aux>` closes a loudspeaker-to-microphone loop around a canceller and a frame-synchronous forward chain of ratio 1:1, refusing a `Forward` with a control. The guard's commands are catenae's events. A closed loop has no tail. The canceller's `path()` is checked at the boundary. `float` and `double`; each stage's contract compiles at q31 and its arithmetic is refused there, fixed point deferred. The `float` pins are checked on every target, the `double` pins where the target's `double` arithmetic rounds correctly, every limit everywhere. The claims run in a job of their own on one Linux leg at `boundary`. The presets stay MuTap's, a talker who pauses a Limit (2026-12-17). |
| A3 | **Namespace `cat_af::`**, opened by `CAT_AF_BEGIN_NAMESPACE` and closed by `CAT_AF_END_NAMESPACE` (`include/cat_af/namespace.h`), an inline namespace inside it spelled by catenae's `CATENAE_CHECKS_NAMESPACE`, so a compiled function's name carries the check level and an object built at one level does not link into an image built at the other; what holds a transform is inside a second, `CAT_AF_BEGIN_FFT_NAMESPACE`, spelled by `CATENAE_FFT_NAMESPACE`. A trait of catenae's is specialised in `namespace catenae`. Headers are `include/cat_af/`, macros and guards `CAT_AF_`, requirements `CAF-` (2026-12-18). |
| A4 | **catenae is a checkout at a pin**, as catedyn's is. No submodule and no `FetchContent`. The pin is `catenae.pin`; the checkout is `../catenae`, or where `CAT_AF_CATENAE_ROOT` names it; an including project's own `catenae::catenae` wins; configure stops when the checkout is not at the pin, unless `-DCAT_AF_CHECK_PIN=OFF` (`cmake/cat_af_catenae.cmake`). `scripts/fetch_catenae.sh` fetches it. |
| A5 | **The move is made once** (2026-12-18). The files move from `AEC` at `4a3c42d`, the merge of its pull request 139, and are cat-af's own from then, edited by hand; `AEC` does not merge into catenae's `main` and stays as the record. There is no carry script and no second copy. `NOTICE.md` lists each file and what the move changed. |
| A6 | **The requirements are `CAF-`**, their numbers kept from `AEC`'s `CAT-`. A test that cites a requirement of catenae's keeps its `CAT-`. |
| A7 | **catenae's rules, by name**, as section 3 lists them, with the few it does not adopt and why. |
| A8 | **CMake alone**, until waf is asked for. |
| A9 | **Every leg from the seed**: section 6's. catenae's CI does not build cat-af; cat-af's nightly builds against catenae's `main` beside its pin and reports, and a break found there is raised in catenae. |
| A10 | **No licence is chosen**: no licence file and no identifier. The banner is `Copyright 2026 Timothy Place`. MuTap's licence text is kept in `NOTICE.md` for the files carried from it. |
| A11 | **`main` is reached by pull request.** It was seeded with `README.md` and `NOTICE.md` alone (`9803623`). |
| A12 | **The pages after catenae's CB7, as catedyn's** (2026-12-18). The seed brings the library, the batteries, the claims, the example programs, the ratchet's rows and the design documents; the C ABI's sections, the notebooks `echo` and `feedback`, the guide's pages Echo and Feedback, and the probe sets with their ceilings and link gates come after, when catenae's workshop takes a second tree's probes and record, C ABI manifest, notebooks and site (catenae's CB7, its `docs/design/breakout.md`). |
| A13 | **MuTap is retired by the maintainer's decision**, as catenae's D15 retired DspTap and SampleRateTap (the cancellers' design, section 13). |

## 2. What is here

`include/cat_af/` and `src/` are the library: `canceller.h` and `canceller_design.h` (the
designer `src/canceller_design.cpp`, the stage's compiled part `src/canceller.cpp`), the
prewhitening's kernel (`detail/prewhitening_kernel.h`, `detail/pitch_search.h`,
`src/prewhitening.cpp`), `residual_suppressor.h` and `residual_suppressor_design.h` (their kernel
`detail/suppressor_kernel.h`, `src/residual_suppressor.cpp`, `src/residual_suppressor_design.cpp`),
`feedback_loop.h`, `howl_guard.h`, `howl_detector.h` (`src/howl_detector.cpp`) and
`half_wave_decorrelator.h`, with the canceller's kernel `detail/canceller_kernel.h`. `cat_af/cat_af.h`
includes every public header. `tests/` is the battery in three images (`cat_af_tests_canceller`,
`cat_af_tests_feedback`, `cat_af_tests_suppressor`) and two claims images built only with
`-DCAT_AF_BUILD_CLAIMS=ON` (`cat_af_tests_feedback_claims`, `cat_af_tests_echo_claims`), over the
harness in `tests/support/cancellers/` and MuTap's rooms (`tests/fixtures/rooms/`, written by
`tools/fixtures/make_rooms.py`), with the compile-fail cases (`tests/compile_fail/`), the link
cases (`tests/link/`) and cat-af's own fixtures (`tests/fixtures/cat_af_fixtures/`). `examples/`
holds the designs as tables and two programs, a call at 16 kHz (`echo.cpp`) and the guarded loop
at 48 kHz (`feedback.cpp`). `capi/` is the C ABI's sections under the prefix `cat_af_c_`, its battery
and C11 consumer in `tests/capi/`, and `notebooks/` the executed notebooks over it, `echo` and
`feedback`, the sources of the guide's figures. `guide/` is the guide, About, Echo, Feedback and the
Glossary, its listings included from `examples/`, and `docs/` with `docs/reference.md` and
`docs/glossary.md` the reference's, the site built by catenae's `scripts/build_site.sh`
(`.github/workflows/docs.yml`). `bench/` holds the ratchet's 19 rows and the probe sets `canceller`,
`echo` and `feedback` with their ceilings (`bench/README.md`).
`requirements/` holds the StrictDoc documents. `docs/design/` holds the two designs, `docs/audits/`
their audits and responses and `docs/sketches/cancellers/` their sketches, MuTap's oracle among
them: the record, as it was written in catenae. `NOTICE.md` lists what is carried and what is
written here from catenae's.

## 3. The rules adopted from catenae

cat-af adopts these of catenae's decisions by name, as catenae's `PLAN.md` words them, with cat-af's
names where they name catenae's:

- D2: strict C++17, one code path, clean at 17, 20 and 23.
- D21 and D22: no exceptions, no RTTI, no heap; what can fail returns a `status` or an
  `expected`, outside the audio path.
- D34, D50 and D54: a stage is a configuration; its state and its workspace are plain
  aggregates. D49: the configuration resets the state.
- D6, D13, D29 and D42: channel counts, formats, ratios and layouts are compile-time; a chain
  is a type. D35 and D10: a stage publishes how its output arrives.
- D27: run-time checks where a caller's buffers enter, the library's promises at the audit
  level.
- D24 and D36: a stage is `<name><S, ...>`, the sample type first and always written.
- D4: templates whose numbers matter are headers, the rest one static library.
- D28: the FFT back ends are catenae's, chosen per sample type at build time; what holds a
  transform says so (A3).
- D40: include guards, `CAT_AF_<PATH>_<FILE>_H`. D20 and D30: naming and formatting, by
  catenae's `.clang-format` and `.clang-tidy`.
- D31: warnings are errors under catenae's sets. D23: MISRA C++:2023 and ASIL B in mind,
  nothing claimed.
- D12: published literature only, cited; honest limits stated and pinned by a test.
- D32: a header's requirements are a StrictDoc document, each limit a requirement a test pins.
- D53: a guide chapter is written by a spawned agent on the Fable model.
- D64: the words *buffer*, *segmented stage*, *hop*, *chunk* and *split*, and every factory a
  `from_spec()`.
- STYLE.md and the glossary's words; one home per fact; a measured number quoted with the
  command that reproduces it, and never typed in.

Not adopted: D26, the amalgamation (cat-af ships none); waf (A8). D3's rule of no submodules holds
by A4.

## 4. Build and test

```sh
scripts/fetch_catenae.sh                       # catenae at the pin, into ../catenae
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release # -DCATENAE_CHECKS=audit, -DCATENAE_CXX_STANDARD=20
cmake --build build
ctest --test-dir build --output-on-failure     # -L compile_fail, -L link
```

The claims: `-DCAT_AF_BUILD_CLAIMS=ON`, then `ctest --test-dir build -L claims`. The rows:
`bench/README.md`. catenae's source checks read this tree's `workshop.toml` when given `--root .`:
`check_guards.py`, `check_layout.py`, `check_umbrella.py`, `check_detail.py`,
`check_requirements.py` (the trace, with catenae's `CAT-` read from `../catenae`), and with a
Clang compile database `check_naming.py` and `check_shifts.py`. The cross legs take catenae's
toolchain files: `-DCMAKE_TOOLCHAIN_FILE=../catenae/cmake/arm-cortex-m4-mps2.cmake` and the
others, as catenae's `CLAUDE.md` says.

## 5. The move

`NOTICE.md` lists the files and what the move changed. What the cancellers reached for privately in
catenae was made public there first, in catenae's pull request 143: the generators' `xorshift`, the
check code `argument_out_of_range`, the FFT back ends' word `CATENAE_FFT_NAMESPACE` and the
controlled filter's tangent `svf_fit_g`. No bit of any output moved: the rows count on the host what
they counted on `AEC`, to the instruction (`bench/README.md`).

## 6. The legs

Linux GCC 13 and Clang 18, Windows MSVC, macOS AppleClang, ASan with UBSan, the Cortex-M4 with
soft float, the M4F, the M33 and the M55 under `qemu-system-arm`, and Hexagon under
`qemu-hexagon`, each at C++17 and both check levels, against catenae at the pin
(`.github/workflows/ci.yml`). The canceller image's long checks run under QEMU on the M55 alone,
the feedback image's 24 longest on the hosts and as claims alone (the cancellers' design, Q and T).
A job runs the source checks, clang-format, clang-tidy and the trace, and another executes the
notebooks again against the shared target in catenae's pinned environment and compares what they
print and draw. The nightly builds Linux GCC
13 and Clang 18 at both levels against catenae's `main`, and the claims at the pin when `main` has
a commit from the last day; a run on demand whose `claims` input is set runs the claims too.

The ratchet's rows are counted on catenae's six keys (`.github/workflows/bench.yml`): the
Cortex-M4 with soft float, the M4F, the M33 and the M55 under `qemu-system-arm`, Hexagon under a
plugin-enabled `qemu-hexagon`, and the host under callgrind, each gated against
`bench/baselines.json` within catenae's `scripts/icount.py`'s tolerance. On the five QEMU keys the
probes' sizes, start-up and stack are gated against `bench/ceilings.json` by catenae's
`scripts/ceilings.py`, and on the four Arm keys its `scripts/link_gate.py` holds them to no software
double and no allocator.

## 7. Milestones

| | What | State |
|---|---|---|
| AF1 | **The seed**: the move from `AEC` at `4a3c42d`, the build over catenae at the pin, the requirements as `CAF-` and their trace, the tree's file for the source checks, the batteries and the claims, the example programs, the ratchet's rows, and CI on every leg with the nightly. | Written. |
| AF2 | **The pages and the probes** (A12): the C ABI's sections `echo` and `feedback` with the twelfth kind of row, `E`, an entry's event (catenae's pull request 149, CAT-CAPI-012), the notebooks `echo` and `feedback`, cat-af's guide (Echo, Feedback), and the probe sets `canceller`, `echo` and `feedback` with their ceilings and link gates. | The C ABI, the notebooks, the probes and the guide written; the ceilings from AF2's first Bench run, 50450768727. |
| | **MuTap's retirement** (A13). | The maintainer's. |

## 8. What is open

No roadmap is decided. The cancellers' design leaves these, each the maintainer's: fixed point
(deferred by A2); a stage in the STFT's domain, for which the subband sketch is the evidence
(`docs/sketches/cancellers/subband/`, the design's 12.8); and O5, MuTap's prior-art record, which
waits on counsel.
