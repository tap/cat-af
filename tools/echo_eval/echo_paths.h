//
// Copyright 2026 Timothy Place
//
// Offline mono loudspeaker and room model selection at 16 kHz.

#ifndef CAT_AF_TOOLS_ECHO_EVAL_ECHO_PATHS_H
#define CAT_AF_TOOLS_ECHO_EVAL_ECHO_PATHS_H

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace echo_eval {

    // Each loudspeaker model drives a separate adaptive room filter.
    // Compare prediction errors on the same mic before any spectral gains.
    // All banks share one workspace and go through the same safety checks.
    template <std::size_t H, typename Filter>
    class echo_paths {
        static constexpr std::array<float, 3> knees{.0625f, .125f, .25f};
        static constexpr std::size_t          curves = 1 + 2 * knees.size();

        // Level detectors at 16 kHz. The first follows
        // average power in both directions. Two have slow releases.
        // The peak detector attacks immediately and decays over 50 ms.
        struct compressor {
            float knee, attack, release;
            bool  peak = false;

            float apply(float x, float& level) const noexcept {
                // Both detectors give 3:1 compression above the knee.
                // No lookahead or makeup gain.
                if (peak) {
                    level             = std::max(std::abs(x), (1.f - release) * level);
                    const float ratio = std::max(1.f, level / knee);
                    return x / std::cbrt(ratio * ratio);
                }
                const float power = x * x;
                level += (power > level ? attack : release) * (power - level);
                return x / std::cbrt(1.f + level / (knee * knee));
            }
        };
        static constexpr std::array<compressor, 4> dynamics{{
            {.04f, 1.f / 256, 1.f / 256},
            {.035f, 1.f / 64, 1.f / 1024},
            {.08f, 1.f / 32, 1.f / 2048},
            {.085f, 1.f, 1.f / 800, true},
        }};
        static constexpr std::size_t               count = curves + dynamics.size();
        std::array<float, dynamics.size()>         levels{};
        using input      = std::array<float, 2 * H>;
        using prediction = std::array<float, 3 * H>;
        using state      = typename Filter::state;
        std::array<state, count>      paths{};
        std::array<prediction, count> predictions{};
        std::array<float, count>      errors{};
        input                         shaped{};
        std::size_t                   selected{}, age{}, successful{};
        float                         microphone{};

        // A fresh filter can challenge the active one after a sudden drop in
        // cancellation. Keep its evidence separate from the slower curve fit.
        state       fresh{};
        prediction  alternative{};
        std::size_t elapsed{};
        float       incumbent{}, challenger{}, excitation{};

        static float error(const prediction& p) noexcept {
            float sum = 0;
            for (std::size_t i = 0; i < H; ++i) {
                const float r = p[3 * i + 1];
                sum += r * r;
            }
            return sum;
        }

        void shape(const input& in, std::size_t k) noexcept {
            shaped = in;
            if (k == 0)
                return;
            if (k >= curves) {
                const auto c     = dynamics[k - curves];
                float&     level = levels[k - curves];
                for (std::size_t i = 0; i < H; ++i)
                    shaped[2 * i] = c.apply(in[2 * i], level);
                return;
            }
            // Same slope at zero for every curve. The soft limiter is odd,
            // monotone and approaches the same asymptote as the hard clipper.
            const float knee = knees[(k - 1) % knees.size()];
            for (std::size_t i = 0; i < H; ++i) {
                const float x = in[2 * i];
                const float t = x / knee;
                shaped[2 * i] = k <= knees.size() ? x / std::sqrt(1.f + t * t) : std::clamp(x, -knee, knee);
            }
        }

        void choose() noexcept {
            age              = std::min<std::size_t>(2400, age + H);
            std::size_t best = 0;
            for (std::size_t k = 1; k < count; ++k)
                if (errors[k] < errors[best])
                    best = k;
            // Wait 150 ms between switches. Demand half the error to leave
            // the linear model, and a 20% improvement on later curve changes.
            // During double talk, reject a winner that explains too little
            // of the microphone to be credible.
            if (age >= 2400 && microphone > H * .00005f && errors[best] < .16f * microphone
                && errors[best] < (selected == 0 ? .5f : .8f) * errors[selected]) {
                selected = best;
                age = elapsed = successful = 0;
            }
        }

        template <typename Check, typename Selector>
        bool recover(const Filter& filter, float mic, prediction& out, Check& check, Selector& selector) noexcept {
            const float current = error(out);
            const bool  moving  = selector.relocating();
            if (current < .15f * mic && mic > H * 1.e-5f)
                successful = std::min<std::size_t>(3200, successful + H);
            if (elapsed > (moving ? 24000u : 11200u))
                elapsed = 0;
            if (elapsed == 0) {
                // Require 200 ms of success or a verified path change.
                // A move can need 1.5 s of overlap instead of 700 ms.
                if ((successful < 3200 && !moving) || current <= .18f * mic || mic <= H * 1.e-5f)
                    return true;
                filter.reset(fresh);
                incumbent = challenger = excitation = 0;
            }
            if (!check(filter, fresh, shaped, alternative))
                return false;
            constexpr float decay = H == 128 ? .8f : .64f;
            incumbent             = incumbent * decay + current;
            challenger            = challenger * decay + error(alternative);
            excitation            = excitation * decay + mic;
            elapsed += H;
            // A new voice alone should not win. Demand both absolute echo
            // removal and a sustained improvement over the active model.
            if (elapsed >= 800 && excitation > H * 1.e-5f && challenger < .55f * incumbent
                && challenger < .36f * excitation) {
                paths[selected] = fresh;
                out             = alternative;
                elapsed = successful = 0;
                errors[selected]     = microphone * (challenger / excitation);
                selector.relearn();
            }
            // During a move, borrow a better prediction one hop at a
            // time. Only the stricter test above can replace filter state.
            else if (moving && elapsed >= 800 && challenger < .85f * incumbent && challenger < .92f * excitation
                     && error(alternative) < current) {
                out = alternative;
            }
            return true;
        }

      public:
        void reset(const Filter& filter) noexcept {
            for (auto& path : paths)
                filter.reset(path);
            levels.fill(0);
            errors.fill(0);
            microphone = 0;
            selected = age = successful = elapsed = 0;
        }

        const state& active() const noexcept {
            return paths[selected];
        }

        const input& reference() const noexcept {
            return shaped;
        }

        template <typename Check, typename Selector>
        bool predict(const Filter& filter, const Filter& design, const input& in, prediction& out, Check check,
                     Selector& selector) noexcept {
            constexpr float decay = H == 128 ? .95f : .90f;
            float           mic   = 0;
            for (std::size_t i = 0; i < H; ++i)
                mic += in[2 * i + 1] * in[2 * i + 1];
            microphone = decay * microphone + mic;
            for (std::size_t k = 0; k < count; ++k) {
                shape(in, k);
                if (!check(design, paths[k], shaped, predictions[k]))
                    return false;
                errors[k] = decay * errors[k] + error(predictions[k]);
            }
            choose();
            out = predictions[selected];
            // The filter passes its input reference through. Reuse it so
            // neither recovery nor selection advances a detector twice.
            for (std::size_t i = 0; i < H; ++i)
                shaped[2 * i] = out[3 * i];
            return recover(filter, mic, out, check, selector);
        }
    };

} // namespace echo_eval

#endif // CAT_AF_TOOLS_ECHO_EVAL_ECHO_PATHS_H
