<!-- Copyright 2026 Timothy Place -->

# About this guide

cat-af is a library of adaptive cancellation for audio: stages that learn the path from a
loudspeaker to a microphone and take out of the microphone what came by it. It has a
canceller, an adaptive filter with its cores `kalman`, `coupled_kalman` and `nlms`, its
prewhitening and its howl guard; the residual suppressor that stands behind it on a call;
`feedback_loop`, which closes a loudspeaker's loop around a canceller; a howl detector;
and the half-wave decorrelator a stereo far end takes. They are in namespace `cat_af::`.

It is a companion library of [catenae](https://tap.github.io/catenae/), built on it, and
its stages are catenae stages. A `cat_af::canceller` joins a
`cat_af::residual_suppressor` with `|`, and the chain they make is a catenae chain. So
most of what a reader needs is in catenae's guide, and is not repeated here:

- **The contracts.** A [stage](https://tap.github.io/catenae/api/stage_contract.html)'s
  configuration, state and workspace, a
  [chain](https://tap.github.io/catenae/api/chain_contract.html), and a
  [control and an event](https://tap.github.io/catenae/api/control_contract.html), by
  which a host commands the howl guard between calls.
- **Memory.** [Where memory lives](https://tap.github.io/catenae/where_memory_lives.html).
- **The callback.** [The audio callback](https://tap.github.io/catenae/audio_callback.html).
- **Hops.** [Bursts and buffering](https://tap.github.io/catenae/bursts_and_buffering.html).
  The canceller is a segmented stage, which takes a hop of frames at a time, and that page
  says what such a stage asks of the buffers a host calls it with.
- **Arithmetic.** [What arithmetic costs](https://tap.github.io/catenae/what_arithmetic_costs.html).
- **Chains.** [Stages and chains](https://tap.github.io/catenae/stages_and_chains.html).
- **Rate.** [Rate and latency](https://tap.github.io/catenae/rate_and_latency.html).
- **Measuring.** [Measuring](https://tap.github.io/catenae/measuring.html), which explains
  the sizes these pages quote.

The reader is catenae's: an experienced software engineer who has not worked on embedded
hardware.

## The pages

Each page has catenae's three steps: what you would naturally write, what it costs on
the target, measured, with the command that reproduces the number, and what the library
does instead, as code that compiles. Every listing is included from an example the build
compiles and the battery runs.

- [Echo](echo.md). A call: the canceller takes the far end's echo out of the microphone,
  and the residual suppressor takes down what the canceller leaves.
- [Feedback](feedback.md). A microphone that hears its own loudspeaker: the canceller in a
  loop, a model of the talker, and the guard that holds the loop from howling.
- [Glossary](glossary.md). The words these pages use in a fixed sense beyond catenae's.

The reference, with each stage's card, is at [api/](api/index.html).
