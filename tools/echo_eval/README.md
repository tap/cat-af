# Mono echo cancellation experiment

**Keep this processor offline.** The default 16 kHz processor protects many local speech onsets by passing some of the microphone through. That also passes echo. A full-level send can conceal weak speech or a failed canceller. The opt-in `selective` mode estimates which parts of the residual to retain. Both comparisons use development data and do not establish WebRTC parity.

## What runs where

| Path | Prediction and convergence | Downstream behavior |
| --- | --- | --- |
| Default C++ Kalman | Per-bin gain and correction bounds for raw, unguarded designs | Caller supplies the next stage |
| 16 kHz example and corresponding C entries | `kalman_policy::normalized`, 256 × 4 | Existing suppressor in the chain |
| Tool controls | Normalized, 128 × 16 or 256 × 4 | Additional checks, coordinated restart and experimental onset handling |
| Tool `selective` | Normalized, 128 × 16 or 256 × 12 | Lag tracking, transient protection and spectral suppression |
| `kalman_policy::mutap_reference` | Historical correction for numerical controls only | No new protection |

The 48 kHz example retains the default policy. Rebuild C++ consumers because the template signature changed. The C API declarations and table values are unchanged. Query allocation sizes again. On the tested host the 16 kHz chain and canceller each need eight more state bytes, now 100720 and 36112 respectively. Old capacities failed initialization. The 48 kHz sizes were unchanged.

For the normalized filter, each bank's sum of absolute taps is limited to eight during acquisition. In exact arithmetic, a render history bounded by 0.1 then predicts at most 0.8, leaving room for a 0.1 microphone input. This argument applies to the constrained filter during acquisition. Projection stops after 1024 samples in adapted hops with nonzero render energy. Quiet playback counts. Silence and frozen hops do not. A permanent limit damaged long-path cancellation. An optional unit-energy projection also reduced raw attenuation from 124.6 to 9.4 dB on a valid gain-1.5 path at hop 256.

On every hop the normalized stage checks both estimates and residuals. Nonfinite values reject the hop. An estimate that exceeds unit magnitude also has to exceed four times the microphone power over that hop to trigger a reset. The stage limits the output residual and estimate independently after subtraction. On rejection it resets both banks, preserves the finite reference, clamps the dry microphone to unit magnitude, substitutes zero for nonfinite inputs and emits zero estimate. The C chain's suppressor keeps its own history. The tool additionally checks inputs, model health and the send, resets downstream state on faults and substitutes delayed dry audio through the next priming hop.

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
/tmp/echo-eval 256 detect selective --drain < render-mic.f32 > selective.f32
```

Input consists of interleaved render and microphone samples in normalized native float32. The regression script uses a little-endian host. Output is mono float32 delayed one hop. For N > 0 the default writes N samples and `--drain` writes N + H. Discard exactly H leading samples on a drained run to align all N outputs. An incomplete pair is an error.

- Choose hop `128` or `256`. The model lengths differ, so this comparison changes both timing and path coverage.
- `detect` is the default. `combined` adds the experimental unit-energy projection.
- `original` omits the local intervention. `release` lifts the receive guard according to confidence. The default `protect` can also blend in up to 90% delayed mic. These three modes coordinate the suppressor latch with the canceller.
- `selective` replaces that suppressor and dry blend, keeping the same one-hop delay and fault recovery. The 256-sample version triples the number of partitions and raises the uncertainty decay from 0.5 to 0.72. The 128-sample version keeps its original filter length and prior.
- Standard error gives one CSV record in this order — invalid inputs, model faults, send faults, dry hops, energy projections, peak main estimate, peak shadow estimate, peak output, final latch, current rescues, tap projections, nonfinite events, pre-intervention send peak, local hops and release hops. Rejected core estimates do not enter the reported peaks. Inspect fault counts too. In `selective`, the raw peak is the candidate send before fault substitution, local hops count active frames with local evidence or a weak echo match, and release hops stay zero.

## Default protect mode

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

## Selective residual suppression

The tool searches delays from 0 to 2048 samples on pre-emphasized audio. The dominant lag aligns the render spectrum with the microphone and the adaptive residual. Before convergence, a signed single-tap estimate provides partial cancellation. After a good prediction, a transient floor limits adaptation to sudden local energy. A correlated rise in residual power can restore faster adaptation for 300 ms. Two overlapping sine windows apply per-bin gains using residual power, a decaying render envelope and evidence of local speech. A near-exact direct fit sustained for 80 ms permits scalar subtraction for up to 200 ms without reconfirmation. The fit can follow a polarity reversal or reacquire a moved tap.

This full-rate search costs about 66 million multiply-accumulates per second for the lag cross-products alone. The linear model, spectra and occasional second search add work. No embedded timing result above covers this mode.

The table uses the same six ordered pairs, inputs and fixed output alignment per processor as the controls. Each value is the median of paired dB differences against the same desktop AEC3 build. Echo attenuation compares simulated echo RMS with total output RMS, including any remaining noise. Settled windows cover seconds 5–7. The switch is at 4 s. The short-path speech score covers 7.125–11.5 s.

| Measure against AEC3 | 128 × 16 | 256 × 12 |
| --- | ---: | ---: |
| Short path, startup echo attenuation | −6.15 | −9.87 |
| Short path, settled echo attenuation | +3.81 | −1.60 |
| First second after room switch | −20.68 | −12.50 |
| Long path, settled echo attenuation | −11.52 | −1.29 |
| Saturated loudspeaker, settled echo attenuation | −16.66 | −17.33 |
| Established short-path speech score | +21.75 | +28.49 |

The 256-sample candidate closes most of the long-path gap and improves initial recovery after a switch. Saturation regresses at both sizes from deficits of 13.44 and 12.50 dB. The 128-sample long path also regresses. These remain promotion blockers. The 256 comparison includes a longer adaptive filter, so the gain cannot be attributed solely to suppression.

- All 72 active onset level checks passed. In the 100 ms direct mixtures at +6 and +12 dB speech-to-echo ratios, fitting the two known sources together gave 3.15–14.31 dB preferential rejection across group medians. This measures aligned components only. Distortion can remain outside both fits.
- An additional 96 windows per hop used the same speakers, four simulated paths and local bursts at 0, −6, −12 and +6 dB relative to active echo. Worst fitted voice gains were −2.58 and −2.39 dB. Worst waveform signal-to-error ratios were only 3.13 and 4.29 dB. These development windows share audio and filter state.
- `check.py` uses deterministic synthetic fixtures without speech downloads. It runs the existing checks against both modes, requires over 20 dB early attenuation on two reflections and checks signed local gain within 3 dB, echo gain below 0.1 in magnitude and total error below 0.7 times local RMS on simultaneous-source probes. It also exercises disconnection, delay and polarity changes, weak speech and a fault after direct-path lock.

## Before promotion

1. Recover saturation performance and the shorter model’s long-path loss. Repeat component and waveform scoring with independent speakers, weak local speech from cold start and nonlinear paths. Reject persistent local losses above 3 dB.
2. Improve path-change detection and rapid relearning without false rescues during double talk. Repeat the noisy and noiseless paired recovery tests and the room-switch trials.
3. Coordinate C-chain fault recovery, verify updated storage, and repeat all tests through the exact proposed public entry. The ITU helper generally uses the default policy. The historical notch control retains its original limits on the MuTap reference. The bounded policy has a separate differential test.
4. Verify full-scale calibration on the device. In the 16 kHz notebook stability sweep, unscaled peaks of 1.41 give a 3.66 dB span and fixed 6 dB headroom gives 3.99 dB. Both meet the 5 dB float gate and miss the 3 dB target. Verify target deadlines, independent recordings, listening results and a current WebRTC build before making a competitive claim.
