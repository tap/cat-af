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
3. During acquisition and room changes, freeze adaptation after the first hop when reference RMS is below 0.01 and microphone RMS exceeds twice the reference RMS. During initial acquisition also require microphone RMS above 0.01 so that quiet echoes can train the filter. Continue prediction and advance the history. A quiet reference can also produce a loud echo through an amplifier. After 32 ms of these levels on the unshaped input, let an unlatched bank learn if the tracked lag has confidence over 0.4 and the latest analysis frame independently has the same sign and absolute correlation over 0.4 at that lag. The quiet period alone cannot start learning. Very diffuse, weakly correlated paths can still take longer to acquire.

   The voice detector starts with the original playback signal. After more than 5400 samples of reliable fits, it crossfades to the modeled reference over 200 ms. This keeps tentative compressor settings from making ordinary echo look like a new voice. During acquisition, listen for mic energy before the estimated return and spectral energy inconsistent with the aligned reference. Protect a likely local phrase while still subtracting a useful prediction. Once repeated predictions meet the established reliability test, use the existing double-talk detector.
4. After 64 ms of good predictions at the same dominant lag, look for 32 ms of evidence that the dominant return has moved by at least 2 ms or reversed polarity. Require a failing prediction and agreement with the render. A confirmed move permits a 1.5 s trial even if curve selection recently changed. After 50 ms, allow one hop of the fresh prediction if its recent error is below 85% of the incumbent and 92% of microphone power and it also wins that hop. Promotion still requires both stricter limits in step 2.
5. A displaced reflection or a pending move also starts a temporary 40 ms normalized LMS filter on the selected render. It runs for up to 200 ms after the last cue or through a confirmed move. Seed it with the signed reflection, allow delay corrections during its first 300 ms and truncate the tail at the edge of the render history. Predict each hop before updating on pre-emphasized samples. Outside the broadband case below, before a move is confirmed require at least 0.4 lag confidence to use the short prediction. Blend in the resulting residual only when its windowed energy beats both the mic and the long filter. This estimate never replaces a room model and adds no buffering.
6. During a confirmed move, estimate residual echo in each bin from its past correlation with the aligned render. The old room’s good fits no longer justify opening the mask. On narrowband playback, a temporary drop in spectral similarity is common. To protect speech, look for microphone power beyond the echo envelope or a strong residual peak inconsistent with the reference. When playback and residual energy are both concentrated below 1 kHz, a strong peak alone is ambiguous. Look for excess power with a different spectral distribution. During a move, cap amplification in individual bins when the temporary fit improves the frame overall but makes some bins worse. Reserve the low-frequency onset cue for broadband playback.
7. Broadband playback also permits a provisional 24 ms fit when the dominant delay stays fixed. Require a previously accurate prediction, excitation across at least half the bins by the squared ratio of the L1 and L2 norms, a large new error above 1 kHz and negative correlation with the old prediction. A local onset can briefly meet these conditions. At 32 ms, release the mask unless the old path still overpredicts or the lag tracker has evidence of movement. For the first 64 ms, refine the delay using the current frame. Both temporary filters must beat the same two error estimates. Neither changes the promotion criteria.
8. During this recovery, compare the first 32 ms of microphone power with the preceding 250 ms. Require low-band power in the first 8 ms and across the full onset, low first-difference power and a larger low-frequency share than the render predicts. Renew onset protection on sustained low-frequency excess in the better residual. For a later onset, open the low band immediately in proportion to the extra low-frequency share in the residual compared with the mic. Extend protection for 200 ms only if the recent residual is strongly concentrated or the next frame confirms a separate low-frequency source. Independent spectral peaks can pass at any frequency. Release on loss of lag confidence after 64 ms. The mask lasts up to 1.5 seconds. With no displacement and over 1% residual power, allow up to 250 ms more for the long filter to settle. Bass-heavy reflections can still resemble speech.
9. If playback falls 30 dB below its recent peak and alignment confidence drops during learning, watch for a local onset for 1.5 seconds. A noisy microphone alone cannot prevent pause detection. Require the same signed reflection, at least 100 ms of reliable fits, low estimated leakage and a spectrally distinct residual carrying between 10% and 35% of the microphone power. The lower bound keeps well-cancelled echo from opening the speech mask. Only for this cue, count a fit obscured by steady noise if it still passes the same 12% error test after subtracting the estimated noise power from both sides. This never advances room or compressor learning. Protect that voice for 200 ms at a time. A confirmed move or filter replacement clears this signed-reflection cue. A pause can also interrupt learning before a reflection locks. For one second after playback resumes, broadband playback allows an independent check for low-frequency energy in the residual that is concentrated well beyond the render’s share and spectrally distinct from it. The established double-talk detector takes over at the usual reliability threshold.

Estimate noise from full microphone power over the first 4 ms. Track decreases immediately. Before playback, let the estimate rise quickly or restart after digital silence. If the capture gate opens with playback, initialize from the first 4 ms of the new signal. Limit the rise once echo is possible. On aligned echo without local cues, include the measured noise floor in the suppression of weakly excited bins. After a quiet prefix, a peak in a single bin can come from that background. While the residual stays below the tracked leakage and the microphone fit is good, require more evidence to start a speech hold.

The dominant reflection can follow a weaker direct arrival. Search the microphone samples before the dominant peak for an earlier signed match to the render. Shorten the possible speech interval at a match explaining over 60% of the energy across at least 16 samples. Keep 128 ms of hop energies for late alignment. With a measured noise floor before playback, a leading voice must rise above that floor. With unknown playback history, a level-only cue needs a rise at the return. At lag confidence of 0.3–0.4, require at least 4 ms of lead and a doubling of power. A strong independent spectrum can override the rise test.

A quiet fricative can qualify through negative correlation at lags 2–4 over at least 64 samples. Lag one alone can indicate differenced noise. Reject a narrow resonance when the best fit of the two neighboring samples’ sum to the center sample leaves at most 1/16 of the center signal’s power. A very narrow fricative can still resemble a tone. The detector can also confuse a cut in ongoing playback with a local onset.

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
| Nonlinear paths and fixed-delay room changes | 971–995 | Cuts and faults on every draw. Additional runs at 1375 and 1475. Amplified quiet playback at 971–973. Noise, quiet fricatives and earlier reflections at 971 and 975. |
| Compression, delay changes and both together | 6732–6756 | Low-pass playback on every draw. Two extra filters at 6732, 6748 and 6756. Delayed local onsets at 6732, 6734, 6738 and 6743. Additional room changes at 6936 and 7033. |
| Diffuse room and playback pause | 451–475 | Higher noise levels at 451. |

After three seconds of learning in an unchanged room, add an independent source with the render’s spectrum at 0.7, 1 and 1.4 times echo RMS. Require signed gain within ±3 dB and absolute echo coefficient below 0.1 in **each** of eight consecutive 250 ms windows. A correlation spike during sustained double talk cannot start recovery by itself when the previous fit was already poor and the local detector is active.

The shared-band test drops the playback level by 20 dB when a local source starts in the same band. Use 9-, 17- and 25-sample Hann filters on both sources. Require the same per-window gain and leakage limits plus waveform SNR above 20 dB. A small echo estimate can have a large relative error during local speech. Before overriding voice protection, require that subtraction increased energy, the lag still has support and negative correlation is large relative to both estimate and residual powers.

For the low-pass test, apply a 9- or 17-sample Hann filter before level modulation and restore the original RMS. Also exercise a 25-sample Hann filter and a one-pole filter with coefficient 0.9. Reuse the room responses and noise. In the second after the move require over 30 dB attenuation and no more than 0.2 dB loss against `selective`.

When both playback and the residual concentrate below 1 kHz, an isolated peak during a move can be an echo. Unless the spectral excess is strong, require a second indication of speech within 64 ms before opening the 250 ms voice hold. Before the new lag is confirmed, two consecutive residual peaks with energy above the render envelope protect normal speech gain for 64 ms. The limit on bins amplified by subtraction still applies.

A weak voice can still be masked if it starts at a move and occupies the same band as the echo. In `adaptive`, a sudden loss of a reliable low-frequency fit triggers a 32 ms measurement. Allow one intermediate hop because a move can split a block. Look for a rise in the residual in either of the two buffered hops. Include a suffix from the preceding hop only if its mean residual power also exceeds the onset floor. Leave the old room's quiet prefix out of the fit, prediction and update. Check for negative correlation between the old prediction and its residual. Briefly matching pitches in a stationary room can otherwise resemble a new reflection.

Search all 0–2,048 samples of delay in the pre-emphasized render. Keep the ordinary send if the strongest reflection leaves too little history for a predictor, or if three separated peaks nearly tie. If the third peak has more than half the power of the strongest, check whether the winning render segment repeats at a pitch period of 3–12.5 ms. The longest usable peak delay is 1,345 samples at hop 128 or 1,601 at hop 256, less any samples recovered from the preceding hop. Test up to three delays with a 512-tap response, using every fourth observation and at most 16 conjugate gradient iterations per fit. Accumulate the solve in double precision to keep small common gain changes from amplifying rounding errors in a narrowband fit. If any candidate explains the microphone at low cost, keep the ordinary send. Otherwise, a credible earlier reflection with lower fit cost can move the predictor forward to include a direct arrival outside the strongest peak’s window.

Late reflections can raise fit cost even without a talker. Estimate the previous room's late-to-early energy ratio from two consecutive 32 ms intervals of the lag tracker's cross-correlation, smoothed over about 1.6 s. Increase the minimum cost from 3 toward 10 for a longer tail or a less certain peak. Cap the influence of peak strength because a real second voice also weakens the peak. Require more evidence in proportion to the part of the fit recovered from the preceding hop. If the short fits fail, try a broader echo-only model on the new samples at the selected delay. Use up to 96 ms of render history with a 450-sample power decay. Compare the resulting cost per observation to the expected echo power gain. Estimate the latter from the pre-emphasized microphone and aligned render during reliable fits, giving the measured return loss in dB one quarter of the weight and a nominal 6 dB the rest. A cost at or below 78% of this estimate keeps the ordinary send. A measured old tail that at least doubles the minimum short-fit cost can hide a move into a shorter room. If every reflection clears the original cost floor and only this tail penalty would block recovery, require the broader model to exceed 90% of expected gain. Keep the dominant lag unless an earlier one reduces cost by at least 10%. Use a more heavily regularized initial response, slower adaptation during the first 100 ms and no early blend with a quieter ordinary send for these recoveries. The quiet and disconnect checks still apply. Only the 512-tap predictor runs during subtraction. These heuristics can still confuse changes in room gain, distortion or periodic playback with speech.

If all candidates fail to explain the input, use a more strongly regularized fit to predict echo. Update it with pre-emphasized normalized LMS while the ordinary processor keeps running. After 32 ms a quieter ordinary send contributes one sixteenth at hop 128 or one eighth at hop 256. After 100 ms slow the updates and favor the ordinary send when it recovers, except when it is nearly muted. After 16 ms of prediction, check the next 8 ms of residual power against the recent level and microphone power every millisecond, even during fast adaptation. For abrupt speech endings, look for a step in the microphone using a seventh difference, and require low residual power relative to both levels before releasing. During fast adaptation, release on a drop only when the ordinary send has lower smoothed power than the temporary residual. The 64 ms power estimate starts at zero. For a gradual ending, first observe at least 64 ms beyond the initial room fit, counting the existing lookahead. Until the estimate is 128 ms old, two successive readings below half the reference power can temporarily restore an ordinary send that is already at least 20 dB quieter. In both windows the residual must also correlate negatively with the predicted echo, with a dot product below −25% of residual energy. This reduces false releases during brief pauses. The provisional filter keeps learning through the dip. A rise to 70% of reference power reopens the mix. An 8 ms taper at the end of a 100, 125 or 200 ms voice tests both speech fidelity and the next 100 ms of echo. The same taper on 50 and 75 ms utterances remains difficult to distinguish from ongoing weak speech. A separate 1 ms forward power check runs from every sample. If the microphone is below −63 dBFS and subtraction would add over 6 dB, stop replacement immediately and cap the quiet output at the microphone magnitude for the rest of that hop. Fade out on a drop and retire after 16 ms of sustained quiet, on convergence, if the prediction adds power, or after at most 1.5 s of processing.

The one-hop output delay stays unchanged. For a hop-aligned move detected immediately, the first output the predictor can replace begins 16 ms after the move at hop 128 and at the move itself at hop 256. A late trigger can leave more of the onset under ordinary suppression. The fit adds a burst of CPU work to this offline experiment. It has no measured device deadline guarantee.

The regression suite covers these cases at both hop sizes.

- At seed 6732, shift the echo-only move 3 ms into a hop on all three Hann filters. Repeat the aligned moves with an independent local talker at half the echo RMS. Over the first 50 ms, 100 ms and full second separately, require ±3 dB local gain, absolute echo coefficient below 0.3 and waveform SNR above −2 dB.
- At 17 samples, sweep 16 positions within each hop. Enforce the same limits over the first 100 ms and the full second. At hop 256 check the already-cancelled prefix at offsets 64 and 112. Inject a fault during collection and again during subtraction in separate aligned runs. Compare each restart sample for sample with a cold run. If the acoustic path and local voice disappear together during recovery, require over 30 dB attenuation relative to the previous echo model in both the split suffix and the first hop from the cut. Test cuts during and after fast adaptation with noise or digital silence, including cuts within a 1 ms segment. The digital suffix must be exactly silent.
- At 9 and 17 samples, end speech after 50, 75, 100, 125, 200, 500, 750, 937.5 or 1,000 ms. Require over 30 dB attenuation in the first 100 ms after each ending. Score active speech separately over the full utterance and the first 100 ms when available.
- With echo only, test longer room decays of 450 and 600 samples and new delays of 1,500, 1,650, 1,800 and 1,950 samples. Require over 30 dB in the first 100 ms and first second. In a fixed room, require over 30 dB in four 250 ms windows where voiced playback previously triggered false starts.
- Switch between 215- and 600-sample decays in both directions on seeds 6732–6739. Check the same two echo-only windows. Pair the short-to-long transition at seed 6732 with a local voice and apply the existing gain, echo and SNR bounds over the first 100 ms and full second. For the reverse transition apply both speech windows at seeds 6732, 6733, 6736 and 6738. Check the original short rooms at seed 6734 with the move and local onset 64 and 96 samples into a hop.
- At a local-to-echo RMS ratio of 0.345, multiply both inputs by 1, 0.99999 or 0.5. Undo the scaling and apply the same 50 ms, 100 ms and full-second bounds.
- Repeat 48 ms of shared pitch with differing phase at seeds 5234 and 5258. Over the first 250 ms enforce ±3 dB local gain, absolute echo coefficient below 0.1 and waveform error below 10% of local RMS. Randomized mid-hop moves at seeds 9034, 9039 (stronger late reflection) and 9036 (hop 256, prediction adds power) retain the full-second overlap limits. At seed 9040, require positive waveform SNR from 100 ms to one second at hop 128 and over 30 dB attenuation over the full second of a separate echo-only run at hop 256.
- With competing peaks, check the first 100 ms and the full second at seeds 9034 and 9036 (17 samples, the latter at hop 256), 9037 (25 samples) and 9041 (9 samples). At seed 9037, hop 256, also score the first 50 ms.

The optional recorded check reproduces the 128-sample compression and delay-change regression. Supply the original 16 kHz mono float32 little-endian decodes of LibriSpeech clips 3436-172162-0000 and 198-209-0000. The script verifies the files against the audited hashes. It requires over 30 dB attenuation during the first 100 ms with playback alone and checks the same local gain, echo and waveform limits at 100 ms and 1.5 s with an overlapping talker. An optional third clip (5703-47212-0000) tests a brief dip in local speech at both hop sizes. It becomes the playback and the first clip becomes the local voice. Apply the same double-talk bounds at 100 ms and 1.5 s. The recordings are kept outside the repository.

```sh
python3 tools/echo_eval/check_recorded.py ./echo-eval 3436-172162-0000.ogg.raw 198-209-0000.ogg.raw 5703-47212-0000.ogg.raw
```

The additional offline CI fixtures require over 30 dB attenuation in the second following a simulated room change and on stationary paths in that window. They exercise a smooth saturator and a hard clipper with knees between candidate levels. A separate run starts a local source roughly 6 dB below the echo and checks its signed fitted gain within 3 dB, residual echo coefficient and waveform error during the first 100 ms and after learning. The dry and muted controls fail these checks. A fault after clipping must clear the selected curve and all histories.

The dynamic checks use independent compressor settings and a separate room switch exactly when the weak source begins. All four scenarios require over 30 dB far-only attenuation in the first and last one-second scoring windows. For both the first 100 ms and the full second of overlap, the local coefficient must stay within 3 dB. The absolute echo coefficient must stay below 0.1 for compression and 0.3 during relocation. Waveform signal-to-error ratios must exceed 10 dB and −2 dB respectively. The restart test compares the output following a rejected hop to a cold run sample for sample.

The combined test changes the delay and the room during dynamic compression at the same instant a weak local source starts. It keeps the 30 dB far-only and ±3 dB local gain requirements. Absolute echo coefficients must stay below 0.20 in the first 100 ms and 0.09 over the first second, with waveform signal-to-error ratios above 0 and 4 dB respectively. At seeds 6732, 6734, 6738 and 6743 the same overlap bounds also apply to onsets 250 and 750 ms after the change. A second restart interrupts that recovery. A diffuse-room test pauses playback for 512 ms during acquisition, then scores 400 ms of overlap. It requires over 25 dB far-only attenuation, local gain within 3 dB, an absolute echo coefficient below 0.1 and a waveform signal-to-error ratio above 3 dB. The diffuse test runs at microphone noise RMS 0.00055, 0.002 and 0.0032 with identical limits. Separate startup tests require over 30 dB at 0.0015, 0.002 and 0.0032, with and without 256 ms of microphone noise before playback. Test white noise, three-tap smoothing and a one-pole low-pass with coefficient 0.9. Mute the first 16, 128 or all 256 ms of the white-noise prefix. Without a prefix, also test first-differenced noise and stationary noise centered at 3 kHz. For band-limited onsets at 0.003 RMS, check ±3 dB fitted gain and an absolute echo coefficient below 0.7 over 100 and 300 ms. After a cut or rejected render hop during playback, the first scored second must exceed 15 dB and stay within 0.2 dB of the selective control or better. These synthetic tests use filtered noise. Recorded speech can be substantially harder.

For the early reflection test, place a second, stronger tap 3 or 6 ms after the first. Require over 30 dB attenuation during the first second, with and without a quiet playback prefix. For the gain test, scale the render by 0.1 and the original echo by 0.45, 0.6 or 0.9. Require convergence and more than 25 dB attenuation in the last second in all cases, with more than 30 dB for the two louder echoes. Repeat at 0.6 with a local source of RMS 0.03 in the first second. Require signed gain within 3 dB at 100 ms and one second and over 30 dB final attenuation.

### Held-out measurements

These historical results are for [`5082c65`](https://github.com/tap/cat-af/commit/5082c653468c3b28edf8c028f287ca6e6f39050b). The later review identified a cut at seed 1375 and an established double-talk failure at seed 1475. Both are now development cases. The original evaluation at 5082c65 used 12 fresh draws per family after freezing the onset detector. To replay the inputs, use offsets 400–411 in the three calls in the main loop of `check.py`. This gives seeds 1371–1382, 7132–7143 and 851–862. These diagnostic draws use the same simulator as the development tests. Performance on other loudspeakers or recorded speech can differ.

The tables show the worst measurements across both hop sizes. **Bold** values miss the corresponding CI bound. Each metric is scored separately, so the worst values can come from different trials.

| Echo-only input | First scoring window (dB) | Settled (dB) |
| --- | ---: | ---: |
| Linear startup | 42.50 | — |
| Linear, saturation and clipping at the switch time | 49.29 | 33.58 |
| Changed room, fixed delay | **27.69** | 28.32 |
| Dynamic or peak compression | 37.36 | 34.02 |
| Delay jump | **19.28** | 38.28 |
| Compression and delay jump | 43.01 | 34.58 |
| Diffuse room after playback pause | 27.01 | — |

| Local source and scoring interval | Signed gain range | Max absolute echo coefficient | Min waveform SNR (dB) |
| --- | ---: | ---: | ---: |
| Static curves and fixed-delay change, first 100 ms | 0.885–1.001 | 0.645 | −3.35 |
| Same tests, final 300 ms | 0.882–0.961 | 0.016 | 9.82 |
| Established, 0.7× echo RMS, each 250 ms | 0.742–0.970 | 0.025 | — |
| Established, equal RMS, each 250 ms | 0.869–0.969 | 0.032 | — |
| Established, 1.4× echo RMS, each 250 ms | 0.882–0.987 | 0.037 | — |
| Dynamic or peak compression, 100 ms and 1 s | 0.899–0.997 | 0.030 | 14.31 |
| Delay jump, 100 ms and 1 s | 0.800–0.937 | 0.169 | 0.83 |
| Compression and delay jump, 100 ms | 0.748–1.001 | **0.381** | **−2.21** |
| Compression and delay jump, 1 s | 0.861–0.973 | 0.071 | 4.97 |
| Diffuse room, 400 ms | 0.917–0.999 | **0.102** | 3.97 |

Of 72 fixture runs (three families × 12 draws × two hop sizes), 67 met every bound. All 576 established double-talk windows passed, and every local gain stayed within ±3 dB. The five misses were as follows.

- Echo-only attenuation fell short at seed 1382 (128 frames) and 7135 (both sizes).
- At 7143 (256 frames), compression and a delay jump caused excessive echo and waveform error during the first 100 ms. The full second passed.
- At 854 (128 frames), the diffuse-room echo coefficient reached 0.102 against the 0.1 limit.

An earlier evaluation at [`7537073`](https://github.com/tap/cat-af/commit/7537073cde495cd68a1cf01095c27c6fe76ad3a0) used offsets 100–111. Twelve runs missed a bound. Four quieter double-talk windows also missed with both `selective` and the prior adaptive processor at `20752af`. Neither evaluation set was used for tuning. The two sets have different draws, so their pass counts cannot measure a paired improvement.

Two exploratory sweeps at offsets 200–211 and 300–311 became development data. They exposed quiet onsets at seeds 6936 and 7033, which now have CI coverage. A separate weakness at seed 7034 remains. At 256 frames the first 100 ms had a fitted gain of 0.682, also seen at `20752af`.

## Before promotion

1. Test peak limiting, combined compression and motion, asymmetric distortion, cold weak speech and the shorter model’s long-path loss. Repeat component and waveform scoring with independent speakers, weak local speech from cold start and nonlinear paths. Reject persistent local losses above 3 dB.
2. Improve path-change detection and rapid relearning without false rescues during double talk. Repeat the noisy and noiseless paired recovery tests and the room-switch trials.
3. Coordinate C-chain fault recovery, verify updated storage, and repeat all tests through the exact proposed public entry. The ITU helper generally uses the default policy. The historical notch control retains its original limits on the MuTap reference. The bounded policy has a separate differential test.
4. Verify full-scale calibration on the device. In the 16 kHz notebook stability sweep, unscaled peaks of 1.41 give a 3.66 dB span and fixed 6 dB headroom gives 3.99 dB. Both meet the 5 dB float gate and miss the 3 dB target. Verify target deadlines, independent recordings, listening results and a current WebRTC build before making a competitive claim.
