# Mono echo cancellation experiment

**Keep this processor offline.** The default 16 kHz processor protects many local speech onsets by passing some of the microphone through. That also passes echo. A full-level send can conceal weak speech or a failed canceller. The opt-in `selective` mode estimates which parts of the residual to retain. The opt-in `adaptive` mode also estimates loudspeaker distortion and can replace a stale room model. These comparisons use development data and do not establish WebRTC parity.

## What runs where

| Path | Prediction and convergence | Downstream behavior |
| --- | --- | --- |
| Default C++ Kalman | Per-bin gain and correction bounds for raw, unguarded designs | Caller supplies the next stage |
| 16 kHz example and corresponding C entries | `kalman_policy::normalized`, 256 × 4 | Existing suppressor in the chain |
| Tool controls | Normalized, 128 × 16 or 256 × 4 | Additional checks, coordinated restart and experimental onset handling |
| Tool `selective` | Normalized, 128 × 16 or 256 × 12 | Lag tracking, transient protection and spectral suppression |
| Tool `adaptive` | Same geometry as `selective`, seven static curves, four compressors and a temporary room filter | Selective suppression with extra voice protection during acquisition |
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
/tmp/echo-eval 256 detect adaptive --drain < render-mic.f32 > adaptive.f32
```

Input consists of interleaved render and microphone samples in normalized native float32. The regression script uses a little-endian host. Output is mono float32 delayed one hop. For N > 0 the default writes N samples and `--drain` writes N + H. Discard exactly H leading samples on a drained run to align all N outputs. An incomplete pair is an error.

- Choose hop `128` or `256`. The model lengths differ, so this comparison changes both timing and path coverage.
- `detect` is the default. `combined` adds the experimental unit-energy projection.
- `original` omits the local intervention. `release` lifts the receive guard according to confidence. The default `protect` can also blend in up to 90% delayed mic. These three modes coordinate the suppressor latch with the canceller.
- `selective` replaces that suppressor and dry blend, keeping the same one-hop delay and fault recovery. The 256-sample version triples the number of partitions. At 16 ms the 6–12 ms prior band is inactive, so both 256-sample designs use uniform initial variance. The previous explicit 0.72 setting had no effect. The 128-sample version keeps its original filter length and prior.
- `adaptive` starts with a linear speaker. It runs six additional room filters driven by soft and hard limiting at three levels. The one-hop alignment and fault response stay the same.
- Standard error gives one CSV record in this order — invalid inputs, model faults, send faults, dry hops, energy projections, peak main estimate, peak shadow estimate, peak output, final latch, current rescues, tap projections, nonfinite events, pre-intervention send peak, local hops and release hops. Rejected core estimates do not enter the reported peaks. Inspect fault counts too. In `adaptive`, the latch and rescues describe the current filter. The model peak and projection counters cover all predictors. In both spectral modes, the raw peak is the candidate send before fault substitution, local hops count active frames with local evidence or a weak echo match, and release hops stay zero.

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
- `check.py` uses deterministic synthetic fixtures without speech downloads. It runs the existing checks against `protect`, `selective` and `adaptive`, requires over 20 dB early attenuation on two reflections and checks signed local gain within 3 dB, echo gain below 0.1 in magnitude and total error below 0.7 times local RMS on simultaneous-source probes. It also exercises disconnection, delay and polarity changes, weak speech and a fault after direct-path lock.

## Adaptive loudspeaker and room models

**Use this mode for offline experiments only.** Each candidate models the loudspeaker followed by its own linear acoustic path. At normalized levels of 1/16, 1/8 and 1/4, each pair tests a hard limiter and a smooth curve `x / sqrt(1 + (x / level)^2)`. Three additional models track mean-square level with one-pole attack and release. They divide the reference by the cube root of `1 + level / knee²` for smooth 3:1 compression. The knees and approximate attack/release times are 0.04 at 16/16 ms, 0.035 at 4/64 ms and 0.08 at 2/128 ms. A fourth model follows absolute peaks with immediate attack, a 50 ms decay and a hard knee at 0.085. All detectors advance once per sample, including inactive models. The microphone is unchanged. A single transform and gain stage follows the selected model. All filters share one scratch workspace, with separate state. The optional `combined` projection and the full prediction checks apply to every bank. A rejected prediction restarts the whole processor.

1. Compare smoothed **pre-suppression** error power on the same microphone. Wait at least 150 ms between switches. The new model must explain over 84% of mic energy, halve the error to leave the linear model, or improve on an active nonlinear model by over 20%. This keeps the send gain out of the selection decision.
2. After at least 200 ms of good predictions, a large residual can start a fresh filter for the selected curve. Give it up to about 700 ms. Promote only after at least 50 ms and only when its recent error is below 55% of the incumbent error and 36% of mic power. Keep the render and overlap-add histories through the transition.
3. During acquisition and room changes, freeze adaptation after the first hop when reference RMS is below 0.01 and microphone RMS exceeds twice the reference RMS. During initial acquisition also require microphone RMS above 0.01 so that quiet echoes can train the filter. Continue prediction and advance the history. The voice detector starts with the original playback signal. After more than 5400 samples of reliable fits, it crossfades to the modeled reference over 200 ms. This keeps tentative compressor settings from making ordinary echo look like a new voice. During acquisition, listen for mic energy before the estimated return and spectral energy inconsistent with the aligned reference. Protect a likely local phrase while still subtracting a useful prediction. Once repeated predictions meet the established reliability test, use the existing double-talk detector.
4. After 64 ms of good predictions at the same dominant lag, look for 32 ms of evidence that the dominant return has moved by at least 2 ms or reversed polarity. Require a failing prediction and agreement with the render. A confirmed move permits a 1.5 s trial even if curve selection recently changed. After 50 ms, allow one hop of the fresh prediction if its recent error is below 85% of the incumbent and 92% of microphone power and it also wins that hop. Promotion still requires both stricter limits in step 2.
5. A displaced reflection or a pending move also starts a temporary 40 ms normalized LMS filter on the selected render. It runs for up to 200 ms after the last cue or through a confirmed move. Seed it with the signed reflection, allow delay corrections during its first 300 ms and truncate the tail at the edge of the render history. Predict each hop before updating on pre-emphasized samples. Outside the broadband case below, before a move is confirmed require at least 0.4 lag confidence to use the short prediction. Blend in the resulting residual only when its windowed energy beats both the mic and the long filter. This estimate never replaces a room model and adds no buffering.
6. During a confirmed move, estimate residual echo in each bin from its past correlation with the aligned render. The old room’s good fits no longer justify opening the mask. On narrowband playback, a temporary drop in spectral similarity is common. To protect speech, look for microphone power beyond the echo envelope or a strong residual peak inconsistent with the reference. Reserve the low-frequency onset cue for broadband playback.
7. Broadband playback also permits a provisional 24 ms fit when the dominant delay stays fixed. Require a previously accurate prediction, excitation across at least half the bins by the squared ratio of the L1 and L2 norms, a large new error above 1 kHz and negative correlation with the old prediction. A local onset can briefly meet these conditions. At 32 ms, release the mask unless the old path still overpredicts or the lag tracker has evidence of movement. For the first 64 ms, refine the delay using the current frame. Both temporary filters must beat the same two error estimates. Neither changes the promotion criteria.
8. During this recovery, compare the first 32 ms of microphone power with the preceding 250 ms. Check for energy in the first 8 ms, low first-difference power and a larger low-frequency share than the render predicts. Renew onset protection on sustained low-frequency excess in the better residual. A later onset can trigger it if both recent and current residuals concentrate in the low band. Independent spectral peaks can pass at any frequency. Release on loss of lag confidence after 64 ms. The mask lasts up to 1.5 seconds. With no displacement and over 1% residual power, allow up to 250 ms more for the long filter to settle. Bass-heavy reflections can still resemble speech.
9. If playback falls 30 dB below its recent peak and alignment confidence drops during learning, watch for a local onset for 1.5 seconds. A noisy microphone alone cannot prevent pause detection. Require the same signed reflection, at least 100 ms of reliable fits, low estimated leakage and a spectrally distinct residual carrying between 10% and 35% of the microphone power. The lower bound keeps well-cancelled echo from opening the speech mask. Only for this cue, count a fit obscured by steady noise if it still passes the same 12% error test after subtracting the estimated noise power from both sides. This never advances room or compressor learning. Protect that voice for 200 ms at a time. A confirmed move or filter replacement clears this signed-reflection cue. A pause can also interrupt learning before a reflection locks. For one second after playback resumes, broadband playback allows an independent check for low-frequency energy in the residual that is concentrated well beyond the render’s share and spectrally distinct from it. The established double-talk detector takes over at the usual reliability threshold.

The startup noise estimate uses full microphone power, including low frequencies. Initialize on the first 4 ms and track decreases immediately. During silent playback before the first render, let the estimate rise quickly or restart after digital silence. Limit the rise once echo is possible. Keep 128 ms of hop energies in case the lag locks late. After observed silence, a leading voice must exceed the noise floor. With unknown playback history, require a rise at the estimated return unless a strong local spectrum dominates. A quiet fricative can qualify through negative correlation at one of four short lags across at least 64 samples. Low-pass noise often has high positive correlation. Limit the gain of a suspected cut echo once broadband playback aligns. The detector can still confuse a recording boundary with a local onset.

The following **historical** medians for the seven static curves at `4b5965c` are absolute dB scores on the same development scenes as above. A larger value is better. Each column uses six ordered pairs with repeated speakers. The 256 model covers 192 ms with 16 ms of signal delay. The 128 model covers 128 ms with 8 ms of signal delay. Host buffering adds latency.

| Measure | Selective 128 | Adaptive 128 | Selective 256 | Adaptive 256 | Desktop AEC3 1.3 |
| --- | ---: | ---: | ---: | ---: | ---: |
| Saturated loudspeaker, settled attenuation | 12.4 | 37.2 | 11.7 | 34.2 | 30.6 |
| First second after room switch | 8.5 | 17.7 | 12.1 | 19.1 | 29.9 |
| Short room, startup attenuation | 28.0 | 28.0 | 25.5 | 25.5 | 34.2 |
| Short room, established double-talk spectral score | 28.8 | 28.8 | 34.2 | 34.2 | 7.1 |
| Saturated loudspeaker, double-talk spectral score | 21.7 | 29.8 | 21.0 | 32.2 | 6.5 |

Every pair improved settled attenuation on smooth saturation. At 128 samples one saturated startup still lost 6.6 dB. Recovery lags AEC3 on the room-switch median at both sizes. A static curve cannot represent all speaker behavior. The current adaptive mode uses up to twelve full filter states. The library benchmarks do not measure this tool.

### Development and evaluation draws

The original 13 draws (971–983, 6732–6744 and 451–463) and the next 12 reported in review all informed development. At both hop sizes, CI enforces every existing bound across the resulting 25 draws per family. These vary waveforms and room taps within the same simulator.

| Fixture | Development seeds | Additional controls |
| --- | --- | --- |
| Nonlinear paths and fixed-delay room changes | 971–995 | Playback cuts and faults at 971–983. Noise and quiet fricatives at 971. |
| Compression, delay changes and both together | 6732–6756 | Low-pass playback at 6732–6744. Delayed local onsets at 6732. |
| Diffuse room and playback pause | 451–475 | Higher noise levels at 451. |

After three seconds of learning in an unchanged room, add an independent source with the render’s spectrum at 0.7, 1 and 1.4 times echo RMS. Require signed gain within ±3 dB and absolute echo coefficient below 0.1 in **each** of eight consecutive 250 ms windows. In the separate low-pass test, apply a 9- or 17-sample Hann filter before level modulation and restore the original RMS. Reuse the room responses and noise. In the second after the move require over 30 dB attenuation and no more than 0.2 dB loss against `selective`.

The additional offline CI fixtures require over 30 dB attenuation in the second following a simulated room change and on stationary paths in that window. They exercise a smooth saturator and a hard clipper with knees between candidate levels. A separate run starts a local source roughly 6 dB below the echo and checks its signed fitted gain within 3 dB, residual echo coefficient and waveform error during the first 100 ms and after learning. The dry and muted controls fail these checks. A fault after clipping must clear the selected curve and all histories.

The dynamic checks use independent compressor settings and a separate room switch exactly when the weak source begins. All four scenarios require over 30 dB far-only attenuation in the first and last one-second scoring windows. For both the first 100 ms and the full second of overlap, the local coefficient must stay within 3 dB. The absolute echo coefficient must stay below 0.1 for compression and 0.3 during relocation. Waveform signal-to-error ratios must exceed 10 dB and −2 dB respectively. The restart test compares the output following a rejected hop to a cold run sample for sample.

The combined test changes the delay and the room during dynamic compression at the same instant a weak local source starts. It keeps the 30 dB far-only and ±3 dB local gain requirements. Absolute echo coefficients must stay below 0.20 in the first 100 ms and 0.09 over the first second, with waveform signal-to-error ratios above 0 and 4 dB respectively. At seed 6732 the same overlap bounds also apply to onsets 250 and 750 ms after the change. A second restart interrupts that recovery. A diffuse-room test pauses playback for 512 ms during acquisition, then scores 400 ms of overlap. It requires over 25 dB far-only attenuation, local gain within 3 dB, an absolute echo coefficient below 0.1 and a waveform signal-to-error ratio above 3 dB. The diffuse test runs at microphone noise RMS 0.00055, 0.002 and 0.0032 with identical limits. Separate startup tests require over 30 dB at 0.0015, 0.002 and 0.0032, with and without 256 ms of microphone noise before playback. Test white noise, three-tap smoothing and a one-pole low-pass with coefficient 0.9. The white-noise prefix also runs with the first 16 or 128 ms muted. For band-limited onsets at 0.003 RMS, check ±3 dB fitted gain and an absolute echo coefficient below 0.7 over 100 and 300 ms. After a cut or rejected render hop during playback, the first scored second must exceed 15 dB and stay within 0.2 dB of the selective control or better. These synthetic tests use filtered noise. Recorded speech can be substantially harder.

### Held-out measurements

We reserved 12 additional draws per family and scored the frozen detector at both hop sizes. Use offsets 100–111 in the three calls in the main loop of `check.py` to reproduce the inputs, giving seeds 1071–1082, 6832–6843 and 551–562. We kept these results out of tuning. These draws use the same simulator. Performance on other loudspeakers and recorded speech can differ.

The tables show the worst measurements across both hop sizes. **Bold** values miss the corresponding CI bound. The first table covers echo-only attenuation in dB. The second shows the signed gain range, largest absolute echo coefficient and lowest waveform signal-to-error ratio in dB, with each metric scored separately. The worst values can come from different trials.

| Echo-only input | First scoring window | Settled |
| --- | ---: | ---: |
| Linear startup | 30.13 | — |
| Linear, saturation and clipping at the switch time | 48.93 | 32.22 |
| Changed room, fixed delay | **21.63** | **24.86** |
| Dynamic or peak compression | 41.22 | 33.11 |
| Delay jump | 50.36 | **27.42** |
| Compression and delay jump | **19.28** | 33.02 |
| Diffuse room after playback pause | 28.09 | — |

| Local source and scoring interval | Gain range | Echo | SNR |
| --- | ---: | ---: | ---: |
| Static curves and fixed-delay change, first 100 ms | 0.855–1.001 | 0.658 | −3.54 |
| Same tests, final 300 ms | 0.805–0.958 | 0.013 | 8.98 |
| Established, 0.7× echo RMS, each 250 ms | **0.303**–0.973 | 0.022 | — |
| Established, equal RMS, each 250 ms | 0.866–0.972 | 0.027 | — |
| Established, 1.4× echo RMS, each 250 ms | 0.879–0.985 | 0.031 | — |
| Dynamic or peak compression, 100 ms and 1 s | 0.902–0.993 | 0.027 | 14.14 |
| Delay jump, 100 ms and 1 s | 0.786–0.944 | 0.186 | 0.49 |
| Compression and delay jump, 100 ms | **0.706**–0.983 | 0.139 | 1.53 |
| Compression and delay jump, 1 s | 0.866–0.909 | 0.055 | 5.73 |
| Diffuse room, 400 ms | 0.918–0.973 | 0.090 | 4.54 |

The held-out set is diagnostic. Of 72 fixture runs (three families × 12 draws × two hop sizes), 12 missed at least one limit. Eight echo-only measurements missed, as did the first 100 ms of one simultaneous change. All 384 equal-level and louder 250 ms windows passed. Four of 192 quieter windows fell below −3 dB at seeds 1072 and 1081. The previous adaptive processor at `20752af` and its `selective` control also missed those windows. These remain limitations before promotion.

## Before promotion

1. Test peak limiting, combined compression and motion, asymmetric distortion, cold weak speech and the shorter model’s long-path loss. Repeat component and waveform scoring with independent speakers, weak local speech from cold start and nonlinear paths. Reject persistent local losses above 3 dB.
2. Improve path-change detection and rapid relearning without false rescues during double talk. Repeat the noisy and noiseless paired recovery tests and the room-switch trials.
3. Coordinate C-chain fault recovery, verify updated storage, and repeat all tests through the exact proposed public entry. The ITU helper generally uses the default policy. The historical notch control retains its original limits on the MuTap reference. The bounded policy has a separate differential test.
4. Verify full-scale calibration on the device. In the 16 kHz notebook stability sweep, unscaled peaks of 1.41 give a 3.66 dB span and fixed 6 dB headroom gives 3.99 dB. Both meet the 5 dB float gate and miss the 3 dB target. Verify target deadlines, independent recordings, listening results and a current WebRTC build before making a competitive claim.
