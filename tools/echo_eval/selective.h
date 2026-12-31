//
// Copyright 2026 Timothy Place
//
// Offline mono residual echo suppression at 16 kHz. All holds are in samples.

#ifndef CAT_AF_TOOLS_ECHO_EVAL_SELECTIVE_H
#define CAT_AF_TOOLS_ECHO_EVAL_SELECTIVE_H

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

#include "catenae/fft.h"

namespace echo_eval {

    // Combine a lag-aligned render reference with the linear residual. The
    // reference follows the dominant early reflection, independently of the
    // adaptive filter's longer tail. No oracle delay or talk labels.
    template <std::size_t H, bool Adaptive = false>
    class selective_send {
        static_assert(H == 128 || H == 256);
        static constexpr std::size_t N = 2 * H, history = 2048;
        using block    = std::array<float, H>;
        using frame    = std::array<float, N>;
        using spectrum = std::array<catenae::complex<float>, H + 1>;
        using by_lag   = std::array<float, history + 1>;

        static constexpr auto plan       = catenae::fft_plan<float>::template of<N>();
        using scratch                    = typename catenae::fft_plan<float>::scratch_type;
        static constexpr auto      count = catenae::fft_scratch_size<float>(N);
        std::array<scratch, count> tmp{};
        frame                      window{}, mic{}, error{};
        block                      carry{};
        spectrum                   reference{}, input{}, residual{};
        std::array<float, H + 1>   envelope{};

        std::array<float, history + N + 1> render{}, whitened{};
        by_lag                             correlation{}, render_power{}, cross{}, energy{};
        float                              mic_power{}, previous_mic{}, confidence{}, path{};
        std::size_t                        lag{};

        float       estimate_power{}, error_power{}, estimate_error{}, leakage{1};
        std::size_t recovery{}, reliable{}, near_hold{}, echo_hold{};
        bool        learned{};
        std::size_t since_render{}, voice_hold{};

        // A nearly exact scalar path can be subtracted without masking a
        // weak voice. Queue one hop to match the overlap-add delay.
        block       direct{};
        std::size_t stable{}, fixed_lag{}, remaining{};
        float       fixed_gain{};
        bool        queued{};

        static float unit(float v) noexcept {
            return std::clamp(v, 0.f, 1.f);
        }

        static float square(float v) noexcept {
            return v * v;
        }

        static float power(catenae::complex<float> z) noexcept {
            return square(z.re) + square(z.im);
        }

        static std::size_t tick(std::size_t samples) noexcept {
            return samples > H ? samples - H : 0;
        }

        void analyze(const float* x, spectrum& z) noexcept {
            for (std::size_t i = 0; i < H; ++i)
                z[i] = {x[2 * i] * window[2 * i], x[2 * i + 1] * window[2 * i + 1]};
            auto b = catenae::span<catenae::complex<float>, H + 1>(z.data(), H + 1);
            if constexpr (count > 0)
                plan.forward(b, catenae::span<scratch, count>(tmp.data(), count));
            else
                plan.forward(b);
            z[0].im = z[H].im = 0;
        }

        // The inverse scales by H. The two overlapping sine windows
        // contribute squared weights that sum to one at every sample.
        void synthesize(block& out) noexcept {
            auto b = catenae::span<catenae::complex<float>, H + 1>(input.data(), H + 1);
            if constexpr (count > 0)
                (void)plan.inverse(b, catenae::span<scratch, count>(tmp.data(), count));
            else
                (void)plan.inverse(b);
            for (std::size_t i = 0; i < N; ++i) {
                const float v = window[i] * (i % 2 ? input[i / 2].im : input[i / 2].re) / float(H);
                if (i < H)
                    out[i] = carry[i] + v;
                else
                    carry[i - H] = v;
            }
        }

        // Full-rate lag search on pre-emphasized audio. Use rolling energy
        // and a fraction of peak frame energy to discount near-empty windows.
        // Index k corresponds to lag history-k, including both endpoints.
        void track() noexcept {
            cross.fill(0);
            float excitation = 0;
            for (std::size_t i = 0; i < N; ++i) {
                const float d = mic[i] - .95f * (i ? mic[i - 1] : previous_mic);
                excitation += d * d;
                for (std::size_t k = 0; k <= history; ++k)
                    cross[k] += d * whitened[i + k + 1];
            }
            previous_mic = mic[H - 1];
            double sum   = 0;
            for (std::size_t i = 1; i <= N; ++i)
                sum += square(whitened[i]);
            for (std::size_t k = 0; k <= history; ++k) {
                energy[k] = std::max(0.f, float(sum));
                if (k < history)
                    sum += double(square(whitened[k + N + 1])) - double(square(whitened[k + 1]));
            }
            constexpr float decay   = H == 128 ? .8f : .65f;
            mic_power               = mic_power * decay + excitation;
            const float regularizer = .03f * (*std::max_element(energy.begin(), energy.end()));
            float       best        = 0;
            std::size_t choice      = history;
            for (std::size_t k = 0; k <= history; ++k) {
                render_power[k]   = decay * render_power[k] + energy[k];
                correlation[k]    = decay * correlation[k] + cross[k];
                const float score = square(correlation[k]) / (render_power[k] + .0001f + regularizer);
                if (score > best) {
                    best   = score;
                    choice = k;
                }
            }
            confidence = std::sqrt(best / (mic_power + .0001f));
            if (confidence > .25f)
                lag = history - choice;
            const auto k = history - lag;
            path         = std::clamp(correlation[k] / (render_power[k] + .0001f), -2.f, 2.f);
        }

        struct evidence {
            float mic{}, error{}, ratio{}, similarity{}, related{}, excess{}, peak{}, residual_ratio{};
        };

        // Smooth adjacent bins and hold the render envelope over the tail.
        // Affinities compare magnitude spectra. Excess measures mic power
        // outside the plausible echo envelope, even with a strong far end.
        evidence measure() noexcept {
            evidence e{};
            float    total = 0, overlap = 0, affinity = 0;
            for (std::size_t k = 0; k <= H; ++k) {
                const float d = power(input[k]), r = power(residual[k]);
                const float smoothed = (power(reference[k]) * 2.f + power(reference[k > 0 ? k - 1 : k])
                                        + power(reference[k < H ? k + 1 : k]))
                                       * .25f;
                envelope[k] = std::max(smoothed, (H == 128 ? .82f : .68f) * envelope[k]);
                e.excess += std::max(0.f, d - 2.5f * envelope[k] - float(H) * 4.e-6f);
                e.peak = std::max(e.peak, r / (envelope[k] + .0001f * H));
                overlap += std::sqrt(r * envelope[k]);
                affinity += std::sqrt(d * envelope[k]);
                e.mic += d;
                e.error += r;
                total += envelope[k];
            }
            e.ratio      = e.error / (e.mic + 1e-7f);
            e.similarity = affinity / std::sqrt(total * e.mic + 1e-14f);
            e.excess /= e.mic + 1e-6f;
            e.related        = overlap / std::sqrt(e.error * total + 1e-15f);
            e.residual_ratio = e.error / (total + 1.e-5f);
            return e;
        }

        // Residual power can spike for either a path change or a new voice.
        // Require agreement with the render AND correlation with the current
        // estimate before restoring unguarded adaptation for 300 ms.
        void update_model(const evidence& e) noexcept {
            if (e.ratio < .12f && e.mic > float(H * H) * 1.e-5f)
                learned = true;
            if (e.mic > H * H * 1.e-5f && confidence > .3f && e.excess < .025f) {
                const float estimate = std::clamp(e.residual_ratio, .00003f, .8f);
                // Slow upward tracking limits contamination by local speech.
                leakage += (estimate < leakage ? .09f : .003f) * (estimate - leakage);
            }
            if (e.mic > H * H * 4.e-6f && e.ratio < .12f && confidence > .25f)
                reliable = std::min<std::size_t>(16000, reliable + H);
            constexpr float retain = H == 128 ? .7f : .5f;
            estimate_power *= retain;
            error_power *= retain;
            estimate_error *= retain;
            for (std::size_t i = H; i < N; ++i) {
                const float r = error[i], y = mic[i] - r;
                estimate_power += y * y;
                error_power += r * r;
                estimate_error += y * r;
            }
            const float delta   = estimate_error / std::sqrt(error_power * estimate_power + 1e-13f);
            const bool  changed = e.ratio > .28f && e.related > .65f && e.similarity > .74f && confidence > .39f
                                 && e.excess < .04f && e.mic > H * H * 1.e-5f && std::abs(delta) > .22f;
            recovery = changed ? 4800 : tick(recovery);
        }

        float local_confidence(const evidence& e) noexcept {
            float local = std::max(unit((e.excess - .025f) * 8.f), unit((.6f - e.similarity) * 5.f));
            if (e.mic < float(H * H) * 2.e-6f)
                local = 0;
            // After repeated successful predictions a small novel residual
            // matters even if a much stronger render dominates the mixture.
            if (reliable > 5400 && e.error > H * H * 7.e-7f) {
                const float increase    = unit((e.ratio - .004f) * 100.f);
                const float novelty     = unit((e.peak - .16f) * 7.f);
                const float accurate    = unit((.009f - leakage) * 180.f);
                const float small_error = unit((.22f - e.ratio) * 18.f);
                const float preserve    = recovery ? std::max(small_error, unit((.78f - e.related) * 10.f)) : 1.f;
                local = std::max(local, increase * std::max(novelty * preserve, accurate * small_error));
            }
            near_hold = local > .65f ? 1000 : tick(near_hold);
            return near_hold ? 1.f : local;
        }

        // A voice can lead the first acoustic return. Only use samples in
        // the current frame that precede a credible lag, leaving 1 ms for
        // delay error. Hold this evidence through the start of the phrase.
        bool before_return() const noexcept {
            if (!since_render || since_render > history || lag <= 32 || confidence <= .30f)
                return false;
            float       energy_sum = 0;
            std::size_t samples    = 0;
            for (std::size_t i = 0; i < N; ++i) {
                if (since_render + i >= N && since_render + i + 16 < N + lag) {
                    energy_sum += square(mic[i]);
                    ++samples;
                }
            }
            return samples >= 16 && energy_sum > float(samples) * 1.7e-6f;
        }

        bool protect_voice(const evidence& e) noexcept {
            if constexpr (!Adaptive)
                return false;
            // Once enough successful predictions are available, defer to
            // the established double-talk detector in local_confidence.
            if (reliable > 5400) {
                voice_hold = 0;
                return false;
            }
            if (before_return())
                voice_hold = 16000;
            // A new local sound can also arrive after echo begins. Require
            // both spectral excess and poor agreement with the delayed render
            // before extending protection for half a second.
            if (e.mic > H * H * 5.e-6f && e.excess > .045f && e.similarity < .74f && confidence < .5f && e.ratio > .10f)
                voice_hold = std::max<std::size_t>(voice_hold, 8000);
            voice_hold = tick(voice_hold);
            return voice_hold > 0;
        }

        bool suppress() noexcept {
            const auto e = measure();
            if (confidence > .45f || (confidence > .30f && e.similarity > .77f))
                echo_hold = learned ? 2400 : H;
            else
                echo_hold = tick(echo_hold);
            update_model(e);
            float echo = echo_hold ? 1.f : unit((confidence - .33f) * 6.f);
            if (!learned && e.similarity < .88f)
                echo *= unit((confidence - .35f) * 7.f);
            float      local = local_confidence(e);
            const bool voice = protect_voice(e);
            if (voice && e.error > H * H * 1.e-6f)
                local = 1;

            // Prefer the linear residual unless subtraction is making things
            // worse. Bootstrap with a bounded, signed single-reflection fit.
            // With early voice evidence, use a partial prediction as soon
            // as it reduces error, before the tighter convergence test.
            const float     early       = voice ? unit((.98f - e.ratio) * 3.f) : 0.f;
            const float     use_model   = learned ? unit((2.f - e.ratio) * 2.f) : early;
            const float     direct_gain = unit((confidence - .23f) * 6.f) * path;
            const float     budget      = std::min(leakage, .05f);
            const float     near        = unit((e.excess - .06f) * 4.f);
            constexpr float noise       = H * 4.e-7f;
            for (std::size_t k = 0; k <= H; ++k) {
                const auto  d = input[k], r = residual[k], x = reference[k];
                const float blend     = unit((power(d) / (square(direct_gain) * power(x) + 1e-9f) - .25f) * 2.f);
                const float re        = use_model * r.re + (1.f - use_model) * (d.re - blend * direct_gain * x.re);
                const float im        = use_model * r.im + (1.f - use_model) * (d.im - blend * direct_gain * x.im);
                const float candidate = re * re + im * im;
                const float floor     = std::max(.007f, std::sqrt(noise / (noise + .6f * envelope[k])));
                const float mask =
                    (candidate + noise) / (candidate + noise + 2.f * budget * envelope[k] * (1.f - near));
                const float retain =
                    learned ? std::max(mask, .87f * unit((e.peak - .25f) * 4.f)) : (.98f + .02f * mask);
                const float gain =
                    1.f - echo * (1.f - std::max(floor, local * (voice ? std::max(.95f, retain) : retain)));
                input[k] = {re * gain, im * gain};
            }
            return (local > .5f || echo < .5f) && e.mic > H * H * 1.e-6f;
        }

        // A moved tap can make the held prediction add echo. On loss of
        // agreement, verify a replacement against the newest hop alone so
        // that the previous room cannot dominate the decision.
        void reacquire_direct(float dd) noexcept {
            float best = .85f;
            for (std::size_t k = 0; k <= history; ++k) {
                const auto* x   = render.data() + H + 1 + k;
                float       dot = 0, xx = 0;
                for (std::size_t i = 0; i < H; ++i) {
                    dot += x[i] * mic[i + H];
                    xx += x[i] * x[i];
                }
                const float fit = square(dot) / (xx * dd + 1e-16f);
                if (fit > best && std::abs(dot) < 2.f * xx) {
                    best       = fit;
                    fixed_gain = dot / xx;
                    fixed_lag  = history - k;
                }
            }
        }

        // Require an almost exact single tap for 80 ms, and expire the fit
        // after 200 ms without confirmation. Handle a reversed or disconnected
        // loudspeaker without waiting for the adaptive filter to catch up.
        void queue_direct() noexcept {
            const std::size_t offset = remaining ? fixed_lag : lag;
            const auto*       x      = render.data() + history + H + 1 - offset;
            float             dot = 0, xx = 0, dd = 0;
            for (std::size_t i = 0; i < H; ++i) {
                const float d = mic[i + H];
                dot += x[i] * d;
                xx += x[i] * x[i];
                dd += d * d;
            }
            const float fit  = square(dot) / (xx * dd + 1e-16f);
            const float gain = dot / (xx + 1.e-10f);
            if (fit > .998f && dd > H * 1e-6f && std::abs(gain) < 2.f) {
                stable = (offset == fixed_lag) ? std::min<std::size_t>(1280, stable + H) : H;
                if (stable >= 1280) {
                    remaining  = 3200;
                    fixed_gain = gain;
                }
                fixed_lag = offset;
            }
            else
                stable = 0;
            queued = remaining > 0;
            if (!queued)
                return;
            if (fit > .65f && dot * fixed_gain < 0.f)
                fixed_gain = -fixed_gain;
            if (fit < .15f) {
                if (dd < .45f * square(fixed_gain) * xx)
                    fixed_gain = 0.f;
                if (dd > H * 1.e-6f)
                    reacquire_direct(dd);
                x = render.data() + history + H + 1 - fixed_lag;
            }
            for (std::size_t i = 0; i < H; ++i) {
                const float estimate = fixed_gain * x[i];
                direct[i]            = mic[H + i] - estimate;
                // Only replace the full spectral hop with a valid fit.
                if (!(std::abs(estimate) <= 1 && std::abs(direct[i]) <= 1))
                    queued = false;
            }
            remaining = tick(remaining);
        }

      public:
        selective_send() noexcept {
            for (std::size_t i = 0; i < N; ++i)
                window[i] = std::sin(3.14159265f * (float(i) + .5f) / float(N));
        }

        // A replacement has already beaten the old model. Keep the
        // overlap-add and render histories intact while its tail adapts.
        void relearn() noexcept {
            reliable = near_hold = 0;
            leakage              = 1;
            estimate_power = error_power = estimate_error = 0;
            recovery                                      = 3200;
        }

        bool trained() const noexcept {
            return learned && recovery == 0;
        }

        void reset() noexcept {
            // Spectra and scratch arrays are completely overwritten each hop.
            since_render = voice_hold = 0;
            stable = fixed_lag = remaining = 0;
            queued = learned = false;
            fixed_gain       = 0;
            render.fill(0);
            whitened.fill(0);
            mic.fill(0);
            error.fill(0);
            carry.fill(0);
            correlation.fill(0);
            render_power.fill(0);
            envelope.fill(0);
            lag = recovery = reliable = near_hold = echo_hold = 0;
            estimate_power = error_power = estimate_error = 0;
            leakage                                       = 1;
            mic_power = previous_mic = confidence = path = 0;
        }

        bool process(const std::array<float, 2 * H>& in, const std::array<float, 3 * H>& stages, block& out) noexcept {
            std::copy(render.begin() + H, render.end(), render.begin());
            std::copy(whitened.begin() + H, whitened.end(), whitened.begin());
            for (std::size_t i = 0; i < H; ++i) {
                mic[i]                        = mic[i + H];
                error[i]                      = error[i + H];
                mic[i + H]                    = in[2 * i + 1];
                error[i + H]                  = stages[3 * i + 1];
                render[history + H + 1 + i]   = in[2 * i];
                whitened[history + H + 1 + i] = in[2 * i] - .95f * render[history + H + i];
            }
            if constexpr (Adaptive) {
                if (since_render
                    || std::any_of(render.end() - H, render.end(), [](float x) { return std::abs(x) > 1.e-7f; }))
                    since_render = std::min<std::size_t>(since_render + H, history + H);
            }
            track();
            analyze(render.data() + history + 1 - lag, reference);
            analyze(mic.data(), input);
            analyze(error.data(), residual);
            const bool local = suppress();
            synthesize(out);
            if (queued)
                out = direct;
            queue_direct();
            return local;
        }
    };

} // namespace echo_eval

#endif // CAT_AF_TOOLS_ECHO_EVAL_SELECTIVE_H
