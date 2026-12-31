# Mono echo cancellation experiment

**Keep this processor offline.** The 16 kHz candidate protects many local speech onsets by passing some of the microphone through. That also passes echo. A full-level send can conceal weak speech or a failed canceller. The comparison below uses development data and does not establish WebRTC parity.

## What runs where

| Path | Prediction and convergence | Downstream behavior |
| --- | --- | --- |
| Default C++ Kalman | Per-bin gain and correction bounds for raw, unguarded designs | Caller supplies the next stage |
| 16 kHz example and corresponding C entries | `kalman_policy::normalized`, 256 × 4 | Existing suppressor in the chain |
| This tool | Normalized, 128 × 16 or 256 × 4 | Additional checks, coordinated restart and experimental onset handling |
| `kalman_policy::mutap_reference` | Historical correction for numerical controls only | No new protection |

The 48 kHz example retains the default policy. Rebuild C++ consumers because the template signature changed. The C API declarations and table values are unchanged. Query allocation sizes again. On the tested host the 16 kHz chain and canceller each need eight more state bytes, now 100720 and 36112 respectively. Old capacities failed initialization. The 48 kHz sizes were unchanged.

For the normalized filter, each bank's sum of absolute taps is limited to eight during acquisition. In exact arithmetic, a render history bounded by 0.1 then predicts at most 0.8, leaving room for a 0.1 microphone input. This argument applies to the constrained filter during acquisition. Projection stops after 1024 samples in render hops with mean square above 0.0001. Quiet input can keep the projection active indefinitely. A permanent limit damaged long-path cancellation. An optional unit-energy projection also reduced raw attenuation from 124.6 to 9.4 dB on a valid gain-1.5 path at hop 256.

On every hop the normalized stage checks both estimates and residuals. A nonfinite or out-of-range value rejects the whole hop, substitutes valid mic samples with zero prediction and resets both banks. The C chain's suppressor keeps its own history. The tool additionally checks inputs, model health and the send, resets downstream state on faults and substitutes delayed dry audio through the next priming hop. No sample clipping is used.

Convergence requires render and mic excitation, plausible estimate power and sufficient measured residual reduction. Failed excited hops clear accumulated evidence. Pauses subtract one count. On the 16 kHz example, the latch moved from 0.72 to 1.008 s. Initial overshoot fell from 21.6 to 2.11 dB. The residual reached 20 dB attenuation at 0.512 s.

## Run the offline checks

Use the pinned sibling catenae checkout, a Release CMake build with Unix Makefiles and GCC, Python 3 and NumPy. Run from the repository root. Do not route the stress signals to a device.

```sh
cmake -S . -B build -G "Unix Makefiles" -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
BUILD="$PWD/build" sh tools/echo_eval/build.sh run /tmp/echo-eval
python3 tools/echo_eval/check.py /tmp/echo-eval
/tmp/echo-eval 128 detect protect --drain < render-mic.f32 > send.f32
```

Input consists of interleaved render and microphone samples in normalized native float32. The regression script uses a little-endian host. Output is mono float32 delayed one hop. For N > 0 the default writes N samples and `--drain` writes N + H. Discard exactly H leading samples on a drained run to align all N outputs. An incomplete pair is an error.

- Choose hop `128` or `256`. The model lengths differ, so this comparison changes both timing and path coverage.
- `detect` is the default. `combined` adds the experimental unit-energy projection.
- `original` omits the local intervention. `release` lifts the receive guard according to confidence. The default `protect` can also blend in up to 90% delayed mic. The tool coordinates the suppressor latch with the canceller in every mode.
- Standard error gives one CSV record in this order — invalid inputs, model faults, send faults, dry hops, energy projections, peak main estimate, peak shadow estimate, peak output, final latch, current rescues, tap projections, nonfinite events, pre-intervention send peak, local hops and release hops. Rejected core estimates do not enter the reported peaks. Inspect fault counts too.

## Decision evidence

The matched desktop comparator was Debian WebRTC Audio Processing 1.3-3+b1 with AEC3. Six ordered pairs reused three speakers and simulated paths. Values are paired median differences in dB. Positive favors this processor. Startup and switch use the first second. The speech score is a magnitude-spectrum signal-to-error ratio in established double talk.

| Measure against AEC3 | 128 × 16 | 256 × 4 |
| --- | ---: | ---: |
| Short path, startup echo attenuation | −14.08 | −21.39 |
| Short path, settled echo attenuation | −0.75 | −1.78 |
| First second after room switch | −23.33 | −28.01 |
| Long path, settled echo attenuation | −7.54 | −17.66 |
| Established short-path speech score | +10.13 | +8.44 |

All 72 active onset level checks passed. Fitting the known echo and speech jointly gave only 0.026–0.176 dB of preferential echo rejection across group medians. Separate probes found up to 15.45 dB weak speech loss and 7.95 dB loss during a continuing utterance. Two reflections 10 and 20 ms late at a 1 to 0.75 ratio left only 8.08 and 2.73 dB of initial attenuation respectively.

Before the CI optimizations, the 128 and 256 Arm objects used 108432 and 141984 bytes. QEMU Cortex-M55 instruction counts were 1.60× and 1.10× the previous 256 reference over the primary trial. Quiet 128 reached 1.87× during the first 256 ms. Measure callback bursts and deadlines on hardware before choosing a geometry.

## Before promotion

1. Replace most of the dry blend with selective residual suppression. Score both known components, weak and sustained local speech, and two-reflection echo on the same output. Reject persistent local losses above 3 dB.
2. Improve path-change detection and rapid relearning without false rescues during double talk. Repeat the noisy and noiseless paired recovery tests and the room-switch trials.
3. Coordinate C-chain fault recovery, verify updated storage, and repeat all tests through the exact proposed public entry. The ITU helper generally uses the default policy. The historical notch control retains its original limits on the MuTap reference. The bounded policy has a separate differential test.
4. Verify full-scale calibration on the device. In the 16 kHz notebook stability sweep, fixed 6 dB headroom gives a 3.99 dB span. Unscaled peaks of 1.41 trigger resets and produce a 15.20 dB span, exceeding the 6 dB requirement. Verify target deadlines, independent recordings, listening results and a current WebRTC build before making a competitive claim.
