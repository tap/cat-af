# CLAUDE.md

Guidance for Claude Code when working in this repository.

## What this is

**cat-af**: adaptive cancellation for audio, a companion library built on
[catenae](https://github.com/tap/catenae), in namespace `cat_af::`. `PLAN.md` is the
specification: its section 1 is decided, its section 3 lists the rules of catenae's it adopts by
name. The cancellers were written in catenae on the branch `AEC` (the milestone CX, from MuTap's
echo and feedback cancellers at `c6ce7a7`) and moved here once, from `AEC` at `4a3c42d`
(catenae's D71); their design is `docs/design/cancellers.md` and the joint update's
`docs/design/joint_update.md`, the record as it was written in catenae, whose sections say
`catenae/canceller.h` where the header then was.

**AF1, the seed, is written**: the canceller with its three cores (`kalman`, `coupled_kalman`,
`nlms`), its prewhitening and its howl guard; the residual suppressor; `feedback_loop`; the howl
detector; the half-wave decorrelator; their batteries in three images and the claims in two built
only with `-DCAT_AF_BUILD_CLAIMS=ON`; 22 compile-fail cases and four link cases; the examples
`echo` and `feedback`; the ratchet's 19 rows, their baselines catenae's Bench runs 49922167558 and
49956456973 on `AEC`, the host's equal here to the instruction (`bench/README.md`); and CI on every
leg at both levels with a nightly against catenae's `main` and the claims. **AF2**, the C ABI's
sections, the notebooks, the guide's pages and the probes, comes after catenae's CB7 (`PLAN.md`
A12). Its first part is written: the C ABI under the prefix `cat_af_c_` (`capi/`: the manifest
`cat_af_manifest.h` with the sections `echo` and `feedback` moved from `AEC`, the feedback loop's
guard driven by rows of the twelfth kind, `E`, its events; the header `cat_af_c.h`, the export
list, the build, and catenae's `capi/catenae_c.cpp` compiled for this manifest), its battery and C11
consumer (`tests/capi/`, label `capi`); and the notebooks `echo` and `feedback` (`notebooks/`,
through the bridge `cat_af_py.py` over catenae's `catenae_py.py`), executed against the shared
target, their figures in `guide/src/figures/`, which CI's notebooks job executes again and compares.
Its second part is written too: the probe sets `canceller`, `echo` and `feedback` (`bench/probe/`),
moved from `AEC`, measured on the five QEMU keys by catenae's `scripts/ceilings.py measure --root .`
from `workshop.toml`'s `[ceilings]` against `bench/ceilings.json`, and on the four Arm keys the link
gate (`-L link_gate`), each probe linking no software double and no allocator. And its third: the
guide (`guide/src/`: About, Echo and Feedback, moved from `AEC`, and the Glossary, which prints
`docs/glossary.md`'s rows), the reference's `docs/Doxyfile` and `docs/reference.md`, and the site
built by catenae's `scripts/build_site.sh` (`.github/workflows/docs.yml`). The ceilings are copied
from AF2's first Bench run, 50450768727.

## How to work here

- **The decisions in `PLAN.md` section 1 are the maintainer's, and settled**, as are the rules
  of catenae's it adopts and the choices recorded in the two designs. Do not reopen one; if
  something cannot be built as worded, stop and report.
- **Only catenae's public surface.** No `catenae/detail/` header and no `catenae::detail` name
  anywhere in the tree (`check_detail.py --root .`). A need for one is a finding raised in catenae,
  not a workaround here.
- **The record keeps its words.** `docs/design/`, `docs/audits/` and `docs/sketches/` are as they
  were written in catenae; new text says where a thing is now.
- **A measured number is quoted with the command that reproduces it**, and never typed in: a
  baseline is copied from the run that measured it, and the run is named in `bench/README.md`.
- catenae's `CLAUDE.md` rules on prose, layout, naming, requirements and the guide hold here:
  the banner is `Copyright 2026 Timothy Place`, no licence file and no identifier.

## Git

- Commit messages follow the log: a one-line subject, then a body in plain sentences.
- A change reaches `main` through a pull request whose CI gate passed; nothing is pushed to
  `main` itself. Never open a pull request unless asked.

## Build and test

```sh
scripts/fetch_catenae.sh                         # catenae at the pin, into ../catenae
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release   # -DCATENAE_CHECKS=audit
cmake --build build                              # -DCAT_AF_CATENAE_ROOT=DIR for another checkout
ctest --test-dir build --output-on-failure       # -DCAT_AF_CHECK_PIN=OFF off the pin

cmake -S . -B build-claims -DCMAKE_BUILD_TYPE=Release -DCAT_AF_BUILD_CLAIMS=ON
cmake --build build-claims --target cat_af_tests_feedback_claims cat_af_tests_echo_claims
ctest --test-dir build-claims -L claims --parallel 4   # each claim's medians over the seed sets

cmake -S . -B build-bench -DCMAKE_BUILD_TYPE=Release -DCAT_AF_BUILD_TESTS=OFF -DCAT_AF_BUILD_BENCH=ON
cmake --build build-bench
python3 ../catenae/scripts/icount.py --key host --build-dir build-bench/bench --prefix cat_af_icount_ \
      --baselines bench/baselines.json          # valgrind on PATH; a QEMU key takes --plugin

pip install -r ../catenae/notebooks/requirements.txt    # the notebooks' pinned environment, with fonts-inter
python3 ../catenae/scripts/notebooks.py --root . check   # each re-executed against build/capi
python3 ../catenae/scripts/notebooks.py --root . execute NAME   # after a change a notebook measures

cmake -S . -B build-size -DCMAKE_BUILD_TYPE=MinSizeRel -DCMAKE_TOOLCHAIN_FILE=../catenae/cmake/arm-cortex-m4-mps2.cmake \
      -DCATENAE_M4_FPU=ON -DCAT_AF_BUILD_TESTS=OFF -DCAT_AF_BUILD_EXAMPLES=OFF -DCAT_AF_BUILD_CAPI=OFF \
      -DCAT_AF_BUILD_BENCH=ON
cmake --build build-size
python3 ../catenae/scripts/ceilings.py measure --root . --key m4f --build-dir build-size
ctest --test-dir build-size -L link_gate         # the probes: no software double, no allocator

CATENAE_TESTS="$(cat build/cat_af_test_images.txt)" ../catenae/scripts/build_site.sh .   # the site:
                                                  # doxygen, mdbook 0.4.40, StrictDoc at catenae's pin

C=../catenae/scripts
python3 $C/check_guards.py --root .
python3 $C/check_layout.py --root .
python3 $C/check_umbrella.py --root .
python3 $C/check_detail.py --root .
python3 $C/check_budgets.py --root .
python3 $C/check_requirements.py --root . --checkout CAT=../catenae
python3 $C/check_naming.py -p build-clang --root .   # with a Clang compile database
python3 $C/check_shifts.py -p build-clang --root .
```

The cross legs: `-DCMAKE_TOOLCHAIN_FILE=../catenae/cmake/arm-cortex-m4-mps2.cmake` (with
`-DCATENAE_M4_FPU=ON` for the M4F), `arm-cortex-m33-mps2.cmake`, `arm-cortex-m55-mps3.cmake`,
`-DCMAKE_BUILD_TYPE=MinSizeRel`; Hexagon by catenae's `scripts/fetch_hexagon_toolchain.sh` and
`cmake/hexagon-linux-musl.cmake`. `.github/workflows/ci.yml` runs them all. MuTap's rooms are
written again by `python3 tools/fixtures/make_rooms.py` in the environment
`tools/fixtures/requirements.txt` pins.
