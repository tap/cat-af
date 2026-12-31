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
those runs, and what the rows measured of MuTap's ratios.

The in-place partition constraints and native-order Kalman spectra reduced the instruction
counts in cat-af's Bench run [52875249828](https://github.com/tap/cat-af/actions/runs/52875249828)
at `d701135`. The 33 rows that improved by more than 3 % now use that run's
`measured-<key>.json` counts. They include 15 Hexagon rows, seven each on M33 and M4F,
three on M55 and one on the host. All other baselines and all ceilings are unchanged.

To check the host with catenae at the pin and valgrind on `PATH`:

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

The ceilings below are Bench run
[50450768727](https://github.com/tap/cat-af/actions/runs/50450768727)'s, on `810e83a`, copied
from its five `measured-<key>` artifacts by `ceilings.py`'s own rule; that run had no record yet, so
its gate stopped at each figure, and the next run is the first gated.

<!-- ceilings:begin (scripts/ceilings.py docs; do not edit by hand) -->
Probe `canceller`: each cell is the recorded figure / its ceiling, in bytes (start-up functions: a count).

| figure | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` |
|---|--:|--:|--:|--:|--:|
| `image.bss` | 43,984 / 45,312 | 43,984 / 45,312 | 43,984 / 45,312 | 43,984 / 45,312 | 43,252 / 44,608 |
| `image.data` | 1,580 / 1,664 | 1,580 / 1,664 | 1,580 / 1,664 | 1,580 / 1,664 | 212 / 256 |
| `image.rodata` | 552 / 576 | 544 / 576 | 544 / 576 | 1,172 / 1,216 | 1,136 / 1,216 |
| `image.text` | 39,192 / 40,384 | 34,072 / 35,136 | 33,516 / 34,560 | 32,692 / 33,728 | 43,616 / 44,928 |
| `core.bss` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.rodata` | 448 / 512 | 448 / 512 | 448 / 512 | 448 / 512 | 496 / 512 |
| `core.text` | 17,846 / 18,432 | 14,316 / 14,784 | 14,264 / 14,720 | 14,438 / 14,912 | 19,588 / 20,224 |
| `unit.bss` | 42,968 / 44,288 | 42,968 / 44,288 | 42,968 / 44,288 | 42,968 / 44,288 | 42,968 / 44,288 |
| `unit.data` | 208 / 256 | 208 / 256 | 208 / 256 | 208 / 256 | 208 / 256 |
| `unit.rodata` | 8 / 64 | 8 / 64 | 8 / 64 | 8 / 64 | 0 / 0 |
| `unit.text` | 8,870 / 9,152 | 9,126 / 9,408 | 9,134 / 9,472 | 9,416 / 9,728 | 12,120 / 12,544 |
| `sizeof.design` | 84 / 128 | 84 / 128 | 84 / 128 | 84 / 128 |  |
| `sizeof.state` | 9,216 / 9,536 | 9,216 / 9,536 | 9,216 / 9,536 | 9,216 / 9,536 |  |
| `sizeof.workspace` | 1,816 / 1,920 | 1,816 / 1,920 | 1,816 / 1,920 | 1,816 / 1,920 |  |
| `startup.functions` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `startup.stack` | 12 / 16 | 12 / 16 | 12 / 16 | 12 / 16 |  |
| `stack.make.measured` | 832 / 864 | 816 / 848 | 824 / 856 | 784 / 808 |  |
| `stack.make.static` | 856 / 888 | 832 / 864 | 840 / 872 | 784 / 808 |  |
| `stack.process.measured` | 896 / 928 | 792 / 816 | 792 / 816 | 784 / 808 |  |
| `stack.process.static` | 912 / 944 | 824 / 856 | 824 / 856 | 816 / 848 |  |
| `stack.process_coupled.measured` | 920 / 952 | 800 / 824 | 800 / 824 | 792 / 816 |  |
| `stack.process_coupled.static` | 936 / 968 | 832 / 864 | 832 / 864 | 824 / 856 |  |
| `stack.reset.measured` | 220 / 232 | 204 / 216 | 204 / 216 | 216 / 224 |  |
| `stack.reset.static` | 224 / 232 | 204 / 216 | 204 / 216 | 216 / 224 |  |
| `code.make` | 7,730 / 8,000 | 5,790 / 6,016 | 5,386 / 5,568 | 4,180 / 4,352 |  |
| `code.process` | 19,380 / 19,968 | 15,082 / 15,552 | 15,078 / 15,552 | 15,366 / 15,872 |  |
| `code.process_coupled` | 19,600 / 20,224 | 14,690 / 15,168 | 14,678 / 15,168 | 14,874 / 15,360 |  |
| `code.reset` | 2,194 / 2,304 | 1,480 / 1,536 | 1,480 / 1,536 | 1,532 / 1,600 |  |

Probe `echo`: each cell is the recorded figure / its ceiling, in bytes (start-up functions: a count).

| figure | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` |
|---|--:|--:|--:|--:|--:|
| `image.bss` | 137,104 / 141,248 | 137,104 / 141,248 | 137,104 / 141,248 | 137,104 / 141,248 | 136,372 / 140,480 |
| `image.data` | 1,532 / 1,600 | 1,532 / 1,600 | 1,532 / 1,600 | 1,532 / 1,600 | 168 / 192 |
| `image.rodata` | 13,460 / 13,888 | 13,452 / 13,888 | 13,452 / 13,888 | 13,452 / 13,888 | 13,407 / 13,824 |
| `image.text` | 27,736 / 28,608 | 23,704 / 24,448 | 23,560 / 24,320 | 23,816 / 24,576 | 29,436 / 30,336 |
| `core.bss` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.rodata` | 13,348 / 13,760 | 13,348 / 13,760 | 13,348 / 13,760 | 13,348 / 13,760 | 13,396 / 13,824 |
| `core.text` | 13,832 / 14,272 | 11,332 / 11,712 | 11,302 / 11,648 | 11,456 / 11,840 | 14,872 / 15,360 |
| `unit.bss` | 136,088 / 140,224 | 136,088 / 140,224 | 136,088 / 140,224 | 136,088 / 140,224 | 136,088 / 140,224 |
| `unit.data` | 164 / 192 | 164 / 192 | 164 / 192 | 164 / 192 | 164 / 192 |
| `unit.rodata` | 16 / 64 | 16 / 64 | 16 / 64 | 16 / 64 | 0 / 0 |
| `unit.text` | 4,502 / 4,672 | 4,640 / 4,800 | 4,648 / 4,800 | 4,744 / 4,928 | 6,276 / 6,528 |
| `startup.functions` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `startup.stack` | 12 / 16 | 12 / 16 | 12 / 16 | 12 / 16 |  |
| `stack.process.measured` | 968 / 1,000 | 872 / 904 | 872 / 904 | 872 / 904 |  |
| `stack.process.static` | 968 / 1,000 | 888 / 920 | 888 / 920 | 888 / 920 |  |
| `stack.reset.measured` | 132 / 136 | 116 / 120 | 116 / 120 | 128 / 136 |  |
| `stack.reset.static` | 136 / 144 | 116 / 120 | 116 / 120 | 128 / 136 |  |
| `code.process` | 19,686 / 20,288 | 15,480 / 16,000 | 15,458 / 15,936 | 15,674 / 16,192 |  |
| `code.reset` | 1,786 / 1,856 | 1,070 / 1,152 | 1,070 / 1,152 | 1,106 / 1,152 |  |

Probe `feedback`: each cell is the recorded figure / its ceiling, in bytes (start-up functions: a count).

| figure | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` |
|---|--:|--:|--:|--:|--:|
| `image.bss` | 80,048 / 82,496 | 80,048 / 82,496 | 80,048 / 82,496 | 80,048 / 82,496 | 79,316 / 81,728 |
| `image.data` | 1,700 / 1,792 | 1,700 / 1,792 | 1,700 / 1,792 | 1,700 / 1,792 | 336 / 384 |
| `image.rodata` | 8,052 / 8,320 | 8,044 / 8,320 | 8,044 / 8,320 | 8,044 / 8,320 | 8,031 / 8,320 |
| `image.text` | 34,648 / 35,712 | 30,936 / 31,872 | 30,800 / 31,744 | 31,212 / 32,192 | 38,396 / 39,552 |
| `core.bss` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.rodata` | 7,808 / 8,064 | 7,808 / 8,064 | 7,808 / 8,064 | 7,808 / 8,064 | 7,856 / 8,128 |
| `core.text` | 15,474 / 16,000 | 12,898 / 13,312 | 12,880 / 13,312 | 13,160 / 13,568 | 17,468 / 18,048 |
| `unit.bss` | 79,032 / 81,408 | 79,032 / 81,408 | 79,032 / 81,408 | 79,032 / 81,408 | 79,032 / 81,408 |
| `unit.data` | 332 / 384 | 332 / 384 | 332 / 384 | 332 / 384 | 332 / 384 |
| `unit.rodata` | 148 / 192 | 148 / 192 | 148 / 192 | 148 / 192 | 164 / 192 |
| `unit.text` | 8,514 / 8,832 | 8,614 / 8,896 | 8,618 / 8,896 | 8,746 / 9,024 | 11,996 / 12,416 |
| `startup.functions` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `startup.stack` | 12 / 16 | 12 / 16 | 12 / 16 | 12 / 16 |  |
| `stack.process.measured` | 1,088 / 1,128 | 984 / 1,016 | 984 / 1,016 | 976 / 1,008 |  |
| `stack.process.static` | 1,104 / 1,144 | 1,016 / 1,048 | 1,016 / 1,048 | 1,008 / 1,040 |  |
| `stack.reset.measured` | 272 / 288 | 212 / 224 | 216 / 224 | 216 / 224 |  |
| `stack.reset.static` | 272 / 288 | 212 / 224 | 216 / 224 | 216 / 224 |  |
| `stack.soundcheck.measured` | 96 / 104 | 116 / 120 | 116 / 120 | 92 / 96 |  |
| `stack.soundcheck.static` | 192 / 200 | 216 / 224 | 220 / 232 | 204 / 216 |  |
| `code.process` | 25,336 / 26,112 | 20,844 / 21,504 | 20,770 / 21,440 | 21,150 / 21,824 |  |
| `code.reset` | 3,916 / 4,096 | 2,098 / 2,176 | 2,096 / 2,176 | 2,160 / 2,240 |  |
| `code.soundcheck` | 2,482 / 2,560 | 1,702 / 1,792 | 1,760 / 1,856 | 1,768 / 1,856 |  |
<!-- ceilings:end -->
