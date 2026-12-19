# Glossary {#glossary}

<!-- Copyright 2026 Timothy Place -->

The words cat-af's pages use in a fixed sense beyond catenae's. Every other word, a frame, a
stage, a chain, a design, a spec, a hop, has the sense of
[catenae's glossary](https://tap.github.io/catenae/api/glossary.html), and the guide prints the
same rows as these.

<!-- ANCHOR: words -->
## Cancellation

| Word | Meaning |
|---|---|
| **canceller** | A stage that learns the paths from its references to its microphones and takes each microphone's echo of them away: `canceller`, an adaptive filter, a segmented stage. |
| **reference** | What a canceller is told reaches its microphones, the far end or what its loudspeaker plays: its first channels in, passed through unchanged. |
| **path** | How a reference reaches a microphone, as a filter: the room's, and the canceller's *estimate* of it, its taps `path<Mic, Ref>()` writes, `Partitions` hops of them. Its *misalignment* is the power of the estimated path less the true one over the true one's, in dB. |
| **estimate** | The part of a microphone's signal a canceller's filter explains: each reference through its path, summed. The *residual* is the microphone less it, what the canceller leaves. |
| **explained ratio** | A canceller's estimate power over its microphone's in a hop: near 1 once it has learned the path, above it when the path it learned is gone. |
| **latch** | The point at which a canceller certifies it has converged: its explained ratio above the design's for a hold of hops in a row. A latched canceller stays latched until reset. A howl guard's *latched* microphone is another thing: one held at its floor after its strikes, until a `clear` event. |
| **rescue** | A lift of a latched canceller's uncertainty to its prior, once, so that it learns again: when its estimate holds more than its microphone for a hold of hops (the *drop* rescue), or when its *shadow*, a short filter beside it that learns faster, cancels better for a hold (the *shadow* rescue). |
| **core** | A canceller's update rule, a type it is formed with: `kalman`, whose gain is each bin's own from its uncertainty; `coupled_kalman`, the same over two references coupled; or `nlms`, a normalized step. |
| **coupled** | Of a canceller's two references, updated together: its *coupled* core holds, in each bin of each partition, the covariance between the two references' filter values beside their variances, so that what one reference's filter has learned moves the other's gain. The *diagonal* form, the `kalman` core's over several references, holds the variances alone and takes the references' partitions as more partitions of one filter. |
| **decorrelator** | A stage that adds to each of a canceller's references a part of its own, so that references one far end feeds are no longer alike and a canceller of them can find each path: `half_wave_decorrelator`, Benesty, Morgan and Sondhi's half-wave nonlinearity, the positive half on the even channels and the negative on the odd. Whether what it adds is heard is a measurement, the battery's masking model's. |
| **IPC** | NLMS's reading of how much of its error the references still explain: the error's smoothed coherence with them, corrected for the coherence independent signals show by chance, from 0 to 1. Near 1 while the filter is far from its path; near 0 once it has learned it, or while a near end talks over it. |
| **transient gate** | NLMS's hold of a hop whose error power is past a ratio of its smoothed power before it, a near end's burst that the IPC's smoothing has not yet seen. |
| **near end** | What a microphone hears that no reference explains: the talker in the room, or what a feedback loop's forward path amplifies. A canceller's residual is its estimate of it. |
| **far end** | The other party of a call: what the loudspeaker plays, a canceller's reference. Told from the *near end*, what the microphone hears that is not its echo. |
| **send** | What a call returns to its far end: a residual suppressor's output, one channel a microphone, the near end without the far end's echo. |
| **double talk** | The time both ends of a call talk, when a microphone holds the far end's echo and the near end together. |
| **residual suppressor** | A stage behind a canceller that takes down what its residual still holds of the echo, by a gain in each bin from the canceller's estimate: `residual_suppressor`, a segmented stage, whose output is the send. |
| **comfort noise** | Noise a residual suppressor writes into a bin its gains cut below the noise floor it tracks in the residual, at that floor, so that the send's noise does not come and go with the far end. |
| **return loss** | How far below the far end's signal its echo comes back, in dB: a room's, at the microphone, or a canceller's or a path's, at its residual or its send. |
| **prewhitening** | A canceller's model of its near end, fitted each hop by linear prediction of its residual's last window, by which its references and its microphone are filtered before its core adapts on them, so that a coloured near end correlated with the references through a loop does not bias what the core learns. The canceller cancels with the raw pair. |
| **speech cascade** | `speech_prewhitening`: a prewhitening whose model is a linear predictor and, behind it, a pitch tap at the lag its search finds, for a voice. The *warped predictor*, `warped_prewhitening`, is a predictor over allpass sections, its resolution in the bass, for music. |
| **transient floor** | The Kalman core's hold against a jump in the near end, a ratio in its spec, 0 for off: a bin whose error passes that many times its noise estimate takes the error as its noise, so its gain falls. The feedback preset leaves it off; it costs stable gain on steady tones. |
| **room's limit** | The gain of a feedback loop's forward path at which the loop's gain reaches 1 at the frequency where the room's path is loudest: the reciprocal of that path's largest response. With no canceller the loop howls past it. The *bound* of *stable gain*. |
| **stable gain** | How far a feedback loop's gain can rise, in dB over the bound its open loop's largest response sets, before the loop howls; a canceller's *added* stable gain is that with it in the loop. |
| **howl** | A tone that a feedback loop's gain at or past 1 sustains, rising each time round the loop. A *howl detector* says each hop whether a microphone's signal holds one: a band whose level rises by about the same each loop period, or a hop's power at a ceiling or over the programme's level. |
| **howl guard** | A canceller's policy that holds a gain on each microphone's residual, set by how far the canceller has converged and by a howl detector over the residual: *arming*, low, from reset until the canceller's verdict holds, then *open*; on a *trip*, the detector's catch, *ducked* under that gain by a set depth, held, then *released* by a ramp. A trip soon after opening is a *strike*, each lowering the gain it opens to, and enough of them *latch* the microphone. The deepest duck among the microphones is the *bus gain* a feedback loop applies to its feeds. |
| **soundcheck** | A howl guard's collection, between two events, of its canceller's two statistics in the room as it stands, from which it suggests each microphone's thresholds. |
| **feed** | What a feedback loop sends to its loudspeakers: its forward chain's output, its auxiliary inputs mixed in, which comes back round the room to the microphones and, a delay later, is the canceller's references. |
| **loop period** | The frames a feed takes to come back round a feedback loop as part of a microphone's signal: the canceller's hop, the loop's delay and its forward chain's latency. A howl detector counts a howl's rise per loop period. |
<!-- ANCHOR_END: words -->
