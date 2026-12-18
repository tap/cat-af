# cat-af's rows

The ratchet's workloads, one binary per scenario, `cat_af_icount_<scenario>`, built with
`-DCAT_AF_BUILD_BENCH=ON` at `boundary` and counted by catenae's `scripts/icount.py` on catenae's six
keys (`.github/workflows/bench.yml`), each gated against `bench/baselines.json` within `icount.py`'s
tolerance, as catenae's ratchet gates its own. Hexagon's counts are packets.

| Rows | What they run (`icount/`) |
|---|---|
| `canceller_speech_f32`, `canceller_lpc_f32` | The Kalman canceller at hop 64 and four partitions behind `speech_prewhitening<float, 16, 400, 1024>` and behind `lpc_prewhitening<float, 16, 1024>`, 32 hops of a noise reference and its echo over a pulse train of period 160 (`canceller_main.cpp`); the first's count less the second's is the pitch search's |
| `canceller_echo_48k_f32`, `canceller_echo_16k_f32` | The echo side's Kalman canceller at 48 and 16 kHz, hop 256 by eight and four partitions, the echo preset (`cancellers_main.cpp`, as every row below) |
| `canceller_nlms_48k_f32`, `canceller_coupled_48k_f32` | The NLMS core, and the coupled Kalman core over two far ends, 256 by 8 |
| `suppressor_48k_f32`, `suppressor_16k_f32` | The residual suppressor alone, hop 256 |
| `echo_chain_48k_f32`, `echo_chain_16k_f32` | The canceller and the suppressor as a chain |
| `afc_speech_256_f32`, `afc_speech_64_f32` | The feedback core on the speech cascade, 256 by 8 and 64 by 16 |
| `afc_warped_256_f32`, `afc_warped_64_f32` | The same on the warped predictor |
| `howl_detector_256_f32`, `howl_detector_64_f32` | The guard's detector alone, in a tap, deciding every 256 and every 64 frames |
| `afc_guard_256_f32`, `afc_guard_64_f32` | The speech cascade under the howl guard, its shadow of two partitions; less the speech cascade's count, the guard's |
| `feedback_loop_64_f32` | The guarded canceller at 64 in a `feedback_loop`, a room of three taps |

Each design is a constant of `examples/echo_tables.h` or `examples/feedback_tables.h`, or of the
workload itself; each of `cancellers_main.cpp`'s runs 8192 frames over MuTap's ratchet's corpus (its
`bench/icount/icount_main.cpp` at `c6ce7a7`), and each source's comment gives the shapes. Each folds a
hop's first and last output into a checksum and prints it.

A baseline is never typed in: it is copied from the `measured-<key>` artifacts of the Bench run that
measured it, and the run is named here. The rows were written in catenae, on the branch `AEC`, and
their baselines were measured there, by catenae's Bench workflow on the same keys and toolchains:

| Baselines | Measured by |
|---|---|
| `canceller_speech_f32` and `canceller_lpc_f32`, every key | catenae's Bench run [49922167558](https://github.com/tap/catenae/actions/runs/49922167558) at `12756f0`, 2026-12-16: its `measured-<key>.json` artifacts, the counts copied |
| The 17 rows of `cancellers_main.cpp`, every key | catenae's Bench run [49956456973](https://github.com/tap/catenae/actions/runs/49956456973) at `2e1923c`, 2026-12-17: its `measured-<key>.json` artifacts, the counts copied, and `hexagon`'s from its job's log |

catenae's `bench/README.md` at `4a3c42d` records each row's counts and checksums on every key with
those runs, and what the rows measured of MuTap's ratios. On the host the 19 rows count here what
they counted there, every one equal to its baseline to the instruction, with catenae at the pin
(valgrind on `PATH`):

```sh
cmake -S . -B build-bench -DCMAKE_BUILD_TYPE=Release -DCAT_AF_BUILD_TESTS=OFF -DCAT_AF_BUILD_BENCH=ON
cmake --build build-bench
python3 ../catenae/scripts/icount.py --key host --build-dir build-bench/bench --prefix cat_af_icount_ \
      --baselines bench/baselines.json
```

cat-af's first Bench run counts them on the five QEMU keys; a count that moves beyond the tolerance
there is a finding, and its baseline is recorded again from that run only once the cause is known.
A key took up to 23 minutes on these rows in catenae's run, and twice that on a slow runner, so
`bench.yml` gives a key 90.

## The probes and their ceilings

The size and stack probes (`bench/probe/`), `cat_af_probe_<set>` and `cat_af_stack_<set>`, are built
MinSizeRel on the five QEMU keys and measured by catenae's `scripts/ceilings.py measure --root .`
against `bench/ceilings.json`, as catenae's own are: each image's sections, its start-up, each call's
stack (its static worst path and its painted high-water) and the code it reaches, every figure gated
one-sided against its ceiling, the figure as recorded plus 3 %. They were written in catenae on `AEC`
and move here with the stages. The sets and their calls are `workshop.toml`'s `[ceilings.probes]`:

| Set | What it runs |
|---|---|
| `canceller` | the canceller's designer, which works in float, at 16 kHz by each core (Kalman, NLMS, and the coupled core at two references), and the stage running what it made, hop 64 by four partitions |
| `echo` | the echo side's canceller and residual suppressor at 16 kHz as a chain, from `examples/echo_tables.h`'s tables |
| `feedback` | the feedback side's canceller on the speech cascade under its howl guard, `examples/feedback_tables.h`'s design, in a `feedback_loop` whose forward chain is a gain, with the guard's soundcheck begun and ended |

On the four Arm keys catenae's `scripts/link_gate.py` reads them too (CTest, `-L link_gate`): each
probe links no software-double or double-libm routine, the canceller's designer included, and neither
library nor any probe's object references an allocator. A ceiling is never typed in: it is copied from
the `ceilings-measured-<key>.json` artifacts of the Bench run that measured it, and the run is named
here. To measure on a key (`arm-none-eabi-gcc` and `qemu-system-arm` on `PATH`):

```sh
cmake -S . -B build-size -DCMAKE_BUILD_TYPE=MinSizeRel -DCMAKE_TOOLCHAIN_FILE=../catenae/cmake/arm-cortex-m4-mps2.cmake \
      -DCATENAE_M4_FPU=ON -DCAT_AF_BUILD_TESTS=OFF -DCAT_AF_BUILD_EXAMPLES=OFF -DCAT_AF_BUILD_CAPI=OFF \
      -DCAT_AF_BUILD_BENCH=ON
cmake --build build-size
python3 ../catenae/scripts/ceilings.py measure --root . --key m4f --build-dir build-size
ctest --test-dir build-size -L link_gate
```
