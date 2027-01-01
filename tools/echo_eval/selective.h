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
#include <type_traits>

#include "catenae/fft.h"
#include "overlap_recovery.h"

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
        float                              frame_power{}, mic_power{}, previous_mic{}, confidence{}, path{};
        std::size_t                        lag{};

        float                          estimate_power{}, error_power{}, estimate_error{}, leakage{1};
        std::size_t                    recovery{}, reliable{}, near_hold{}, echo_hold{};
        bool                           learned{};
        std::size_t                    since_render{}, voice_hold{}, model_mix{}, resume{};
        std::size_t                    noise_supported{};
        float                          mic_floor{}, render_peak{};
        std::size_t                    paused{};
        std::array<float, history / H> startup_energy{};
        bool                           observed_silence{}, render_quiet{};

        std::size_t anchor{}, moving{}, change_voice{}, change_pending{}, low_hold{};
        std::size_t anchored{}, pending{}, support{}, peak_hold{};
        bool        inverted{}, previous_peak{};
        std::array<catenae::complex<float>, Adaptive ? H + 1 : 0> echo_cross{};
        std::array<float, Adaptive ? H + 1 : 0>                   history_power{};

        // A temporary 40 ms path can follow the first reflections while
        // the longer room models compete. It cannot replace a room model.
        struct early_path {
            static constexpr std::size_t taps = 640;
            std::array<float, taps>      impulse{};
            frame                        error{};
            spectrum                     residual{};
            std::size_t                  delay{}, age{}, hold{};
        };
        struct unused {};
        std::conditional_t<Adaptive, overlap_recovery<H, history>, unused> weak_speech{};
        std::conditional_t<Adaptive, early_path, unused>                   short_path{};

        // Broadband excitation resolves a new path faster than voiced
        // playback. Keep this provisional state separate from promotion.
        struct broadband_change {
            std::size_t remaining{}, age{}, voice{};
            float       baseline{}, initial{}, total{}, smoothed{}, difference{};
            float       render_low{}, residual_low{};
            bool        displaced{}, onset_pending{};
        };
        broadband_change change{};
        float            recent_mic{};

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
            frame_power  = excitation;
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
            float mic{}, error{}, ratio{}, similarity{}, related{}, excess{}, peak{}, residual_ratio{}, low{},
                low_render{}, residual_low{}, upper_error{};
            bool broadband{};
        };

        // Smooth adjacent bins and hold the render envelope over the tail.
        // Affinities compare magnitude spectra. Excess measures mic power
        // outside the plausible echo envelope, even with a strong far end.
        evidence measure() noexcept {
            evidence e{};
            float    total = 0, overlap = 0, affinity = 0, magnitude = 0;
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
                if constexpr (Adaptive) {
                    magnitude += std::sqrt(envelope[k]);
                    if (k < H / 8) {
                        e.residual_low += r;
                        e.low += d;
                        e.low_render += envelope[k];
                    }
                    else
                        e.upper_error += r;
                }
                e.mic += d;
                e.error += r;
                total += envelope[k];
            }
            if constexpr (Adaptive) {
                e.low /= e.mic + 1.e-6f;
                e.low_render /= total + 1.e-6f;
                e.residual_low /= e.error + 1.e-9f;
                // Effective number of excited bins (squared L1/L2).
                e.broadband = square(magnitude) > .50f * total * float(H + 1) && e.low_render < .48f;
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
        bool update_model(const evidence& e) noexcept {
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
            const float prior_power = estimate_power, prior_cross = estimate_error;
            // Test the fit before adding this hop. Established double
            // talk can briefly push the projection negative even though
            // the room has stayed put.
            const bool fitted = error_power < .25f * estimate_power;
            for (std::size_t i = H; i < N; ++i) {
                const float r = error[i], y = mic[i] - r;
                estimate_power += y * y;
                error_power += r * r;
                estimate_error += y * r;
            }
            const float delta   = estimate_error / std::sqrt(error_power * estimate_power + 1e-13f);
            const bool  matches = e.ratio > .28f && e.related > .65f && e.similarity > .74f && confidence > .39f
                                 && e.excess < .04f && e.mic > H * H * 1.e-5f;
            // During sustained double talk a single correlation spike
            // should not switch off an established local voice.
            const bool recover = !Adaptive || fitted || !near_hold || !learned;
            recovery           = matches && recover && std::abs(delta) > .22f ? 4800 : tick(recovery);
            // A stale estimate subtracts energy that is no longer there.
            // Require anti-correlation and a disrupted upper band. Local
            // low-frequency energy alone should not start reacquisition.
            const bool lost = estimate_error - prior_cross < -.25f * (estimate_power - prior_power);
            return matches && fitted && lost && delta < -.12f && e.upper_error > .30f * e.mic * (1.f - e.low);
        }

        float local_confidence(const evidence& e) noexcept {
            float local = std::max(unit((e.excess - .025f) * 8.f), unit((.6f - e.similarity) * 5.f));
            if (e.mic < float(H * H) * 2.e-6f)
                local = 0;
            // Once another reflection has support, those successful
            // predictions still describe the previous room.
            if (!moving && !support && reliable > 5400 && e.error > H * H * 7.e-7f) {
                // A stationary floor can create spectral peaks even in a
                // small residual. Require extra power above the quiet baseline
                // and bound this correction if the stream began with speech.
                float excess_noise = 0;
                if constexpr (Adaptive)
                    excess_noise = 14.f * H * H * std::clamp(mic_floor - 1.e-6f, 0.f, 9.e-6f);
                const float correction = std::min(.08f, excess_noise / (e.mic + 1.e-6f));
                const float increase   = unit((e.ratio - .004f - correction) * 100.f);
                // A peak in a quiet bin can come from the measured
                // background. While the echo fit is still improving,
                // do not let that peak alone start a speech hold.
                const bool settling = Adaptive && observed_silence && !near_hold && confidence > .45f && e.ratio < .12f
                                      && e.residual_ratio < leakage;
                const float novelty     = settling ? 0.f : unit((e.peak - .16f) * 7.f);
                const float accurate    = unit((.009f - leakage) * 180.f);
                const float small_error = unit((.22f - e.ratio) * 18.f);
                const float preserve    = recovery ? std::max(small_error, unit((.78f - e.related) * 10.f)) : 1.f;
                local = std::max(local, increase * std::max(novelty * preserve, accurate * small_error));
            }
            // Do not carry a noise-only hold across the first playback hop.
            if constexpr (Adaptive) {
                if (!learned && e.mic < H * H * 5.f * std::min(mic_floor, 1.e-5f))
                    local = 0;
            }
            near_hold = local > .65f ? 1000 : tick(near_hold);
            return near_hold ? 1.f : local;
        }

        // Initialize from the first 4 ms of microphone power. A
        // difference-based estimate undercounts low-frequency noise.
        void track_acquisition() noexcept {
            float level = 0;
            for (std::size_t i = H; i < N; ++i)
                level += square(render[history + 1 + i]);
            render_peak  = std::max(level, .99f * render_peak);
            render_quiet = level <= .001f * render_peak;
            if (render_quiet && render_peak > .0001f)
                paused = 16000;
            else if (!render_quiet)
                paused = tick(paused);
            if (!since_render && render_quiet)
                observed_silence = true;
            if (since_render
                || std::any_of(render.end() - H, render.end(), [](float x) { return std::abs(x) > 1.e-7f; }))
                since_render = std::min<std::size_t>(since_render + H, history + H);

            // A credible lag may arrive a hop after the leading signal
            // leaves the analysis window. Save power for each complete
            // hop since playback began, overwriting it after each reset.
            if (since_render && since_render <= history) {
                float sum = 0;
                for (std::size_t i = H; i < N; ++i)
                    sum += square(mic[i]);
                startup_energy[since_render / H - 1] = sum;
            }
            // A gated capture may start on the first render hop. A
            // preceding run of all-zero samples gave no noise estimate.
            const bool opening = since_render == H && observed_silence && mic_floor <= 1.e-12f;
            if (opening)
                observed_silence = false;
            const std::size_t span  = mic_floor > 0 && !opening ? H : 64;
            float             total = 0;
            for (std::size_t i = H; i < H + span; ++i)
                total += square(mic[i]);
            const float observed = std::max(1.e-12f, total / float(span));
            // Let ambient noise replace digital silence during quiet
            // playback. Once playback starts, the next nonzero microphone
            // frame may already be echo.
            const bool  initialize = !mic_floor || opening || (render_quiet && mic_floor <= 1.e-12f);
            const float rise       = render_quiet && !since_render ? 1.25f : 1.003f;
            mic_floor              = initialize ? observed : std::min(observed, mic_floor * rise);
        }

        // An oscillating lead can be quiet speech. Positive short-lag
        // correlation occurs even in stationary low-pass noise.
        bool oscillating_lead(std::size_t first, std::size_t end) const noexcept {
            if (first + 64 > end)
                return false;
            // A differenced noise source is anticorrelated at lag one.
            // A single narrow tone also satisfies x[n-1] + x[n+1] =
            // 2 cos(w) x[n]. Reject a well explained single resonance
            // before treating a few cycles as evidence of a fricative.
            float sum = 0, adjacent = 0, dot_sum = 0;
            for (std::size_t i = first + 1; i + 1 < end; ++i) {
                const float pair = mic[i - 1] + mic[i + 1];
                sum += square(mic[i]);
                adjacent += square(pair);
                dot_sum += pair * mic[i];
            }
            if (adjacent * sum - square(dot_sum) <= .0625f * square(sum))
                return false;
            sum += square(mic[first]) + square(mic[end - 1]);
            for (std::size_t d = 2; d <= 4; ++d) {
                float dot = 0;
                for (std::size_t i = first + d; i < end; ++i)
                    dot += mic[i] * mic[i - d];
                if (dot < -.5f * sum)
                    return true;
            }
            return false;
        }

        // The largest correlation peak may be a late reflection.
        // Search the lead alone so a large later peak cannot hide a
        // weaker direct arrival. Require a coherent signed reflection
        // over at least 16 samples before shortening the lead.
        std::size_t first_arrival(std::size_t end) const noexcept {
            for (std::size_t d = 0; d + 32 <= lag; ++d) {
                const auto start = std::max(N + d, since_render) - since_render;
                if (start + 16 > end)
                    break;
                const auto* x   = render.data() + history + 1 - d;
                float       dot = 0, ref = 0, power = 0;
                for (auto i = start; i < end; ++i) {
                    dot += x[i] * mic[i];
                    ref += square(x[i]);
                    power += square(mic[i]);
                }
                if (square(dot) > .6f * ref * power && ref > 1.e-8f)
                    return d;
            }
            return lag;
        }

        // Only trust a leading voice on its own if we observed silent
        // playback first. A reset or a clip boundary can bisect an ongoing
        // echo. With unknown history look for a distinct rise at the
        // return. A structured lead can be much quieter, or can obscure
        // the rise if it strongly exceeds the aligned render spectrum.
        bool voice_at_return(const evidence& e) const noexcept {
            if (!since_render || since_render > history || lag <= 32 || confidence <= .30f)
                return false;
            if (since_render < lag + 32 || since_render > lag + N)
                return false;
            const auto  first   = since_render < N ? N - since_render : 0;
            const auto  peak    = N + lag - since_render;
            const auto  arrival = peak >= 32 ? first_arrival(peak - 16) : lag;
            float       leading = 0, arrived = 0;
            std::size_t before = 0, after = 0;
            for (std::size_t i = 0; i < N; ++i) {
                if (since_render + i >= N && since_render + i + 16 < N + arrival) {
                    leading += square(mic[i]);
                    ++before;
                }
                if (since_render + i >= N + lag) {
                    arrived += square(mic[i]);
                    ++after;
                }
            }
            const bool distinct = oscillating_lead(first, first + before);
            if (before < 16) {
                for (std::size_t i = 0; (i + 1) * H + 16 <= arrival && (i + 1) * H + N <= since_render; ++i) {
                    leading += startup_energy[i];
                    before += H;
                }
            }
            if (before < 16 || after < 32)
                return false;
            leading /= float(before);
            arrived /= float(after);
            if (observed_silence)
                return leading > std::max(1.7e-6f, 4.f * mic_floor);
            const bool rise = leading < .55f * arrived;
            // At a cut, even the first analysis frame can contain echo
            // predating the reference. Only a strong independent spectrum
            // can override the rise test. Bound the noise correction if
            // speech itself initialized the microphone floor.
            if (e.excess > .50f && e.similarity < .45f && leading > 2.5e-5f)
                return true;
            if (distinct && leading > 1.7e-6f)
                return rise;
            // A short accidental peak just after a cut can mimic a rise.
            // With a marginal lag, require at least 4 ms of lead and
            // a doubling of power. Clipping can weaken a true return.
            const bool supported = confidence > .4f || (before >= 64 && arrived > 2.f * leading);
            return rise && supported && leading > std::max(std::min(1.5f * mic_floor, 2.5e-5f), .035f * arrived);
        }

        // A pause in a partly learned room can leave a quiet local onset
        // below the mixture's excess threshold. Count good fits obscured
        // by stationary noise only for this cue, using the same 12% error
        // test after removing the floor from both powers. Never advance
        // the room or compressor selection counters here.
        bool voice_after_pause(const evidence& e) noexcept {
            // If a pause interrupted initial learning there may be no
            // anchor yet. Look for a low-frequency residual that is both
            // spectrally distinct and stronger than the render suggests.
            if (paused && e.broadband && e.ratio > .10f && e.ratio < .55f && e.residual_low > .67f
                && e.residual_low > e.low_render + .30f && e.related < .82f && e.mic > H * H * 1.e-5f)
                return true;
            resume = tick(resume);
            if (!resume)
                noise_supported = 0;
            if (learned && confidence < .1f && render_quiet)
                resume = 24000;
            if (!resume)
                return false;
            const float floor = H * H * std::min(mic_floor, 1.e-5f);
            if (e.ratio >= .12f && e.mic > 16.f * floor && confidence > .25f
                && e.error - floor < .12f * (e.mic - floor))
                noise_supported = std::min<std::size_t>(1600, noise_supported + H);
            return reliable + noise_supported >= 1600 && leakage < .04f && anchored >= lock_time && lag == anchor
                   && inverted == (path < 0) && e.ratio > .10f && e.ratio < .35f && e.peak > .5f && e.related < .76f
                   && e.error > H * H * 4.e-6f;
        }

        bool protect_voice(const evidence& e) noexcept {
            if constexpr (!Adaptive)
                return false;
            // Once enough successful predictions are available, defer to
            // the established double-talk detector in local_confidence.
            if (reliable > 5400) {
                noise_supported = resume = voice_hold = 0;
                return false;
            }
            if (voice_after_pause(e))
                voice_hold = std::max<std::size_t>(voice_hold, 3200);
            if (voice_at_return(e))
                voice_hold = 16000;
            // A new local sound can also arrive after echo begins. Require
            // both spectral excess and poor agreement with the delayed render
            // before extending protection for half a second.
            if (since_render > 512 && e.mic > H * H * std::max(5.e-6f, 5.f * std::min(mic_floor, 1.e-5f))
                && e.excess > .045f && e.similarity < .74f && confidence < .5f && e.ratio > .10f)
                voice_hold = std::max<std::size_t>(voice_hold, 8000);
            voice_hold = tick(voice_hold);
            return voice_hold > 0;
        }

        static constexpr std::size_t lock_time = 1024; // 64 ms of good cancellation

        // A large residual alone could be double talk. Require 32 ms of
        // evidence for a different dominant reflection.
        void track_change(const evidence& e) noexcept {
            moving = tick(moving);
            if (moving)
                return;
            const bool excited = e.mic > H * H * 2.e-6f;
            if (anchored < lock_time) {
                if (excited && e.ratio < .12f && confidence > .45f) {
                    anchored = lag == anchor ? anchored + H : H;
                    anchor   = lag;
                    inverted = path < 0;
                }
                return;
            }
            const auto  k        = history - anchor;
            const float old      = square(correlation[k]) / (render_power[k] + .0001f);
            const bool  shifted  = std::max(lag, anchor) - std::min(lag, anchor) >= 32;
            const bool  reversed = lag == anchor && (path < 0) != inverted && confidence > .4f;
            if ((!shifted && !reversed) || !excited || e.ratio < .3f || confidence < .28f || e.similarity < .68f
                || e.excess > .12f || (!reversed && old > .35f * square(confidence) * mic_power)) {
                support = tick(support);
                return;
            }
            support = lag == pending ? support + H : H;
            pending = lag;
            if (support >= 512) {
                noise_supported = resume = 0;
                moving                   = 24000;
                echo_cross.fill({});
                history_power.fill(0);
                support = anchored = 0;
            }
        }

        // Use only new mic samples during the first 32 ms. An eight-sample
        // average estimates low-frequency energy without including the old
        // room from the overlapping half of the spectral window.
        void observe_change(const evidence& e, bool disrupted) noexcept {
            const float prior = recent_mic;
            recent_mic += (float(H) / 4000.f) * (e.mic / float(H * H) - recent_mic);
            // The same delay can survive a change of reflections. Give
            // the long model up to 250 ms extra to reach 1% error power.
            const bool settling = !change.displaced && change.age < 28000 && e.ratio > .01f;
            if (change.remaining > H || !settling)
                change.remaining = tick(change.remaining);
            if (!change.remaining && !paused && disrupted && e.broadband && reliable >= 5400) {
                change           = {};
                change.baseline  = prior;
                change.remaining = 24000;
            }
            if (change.age > 1024 && confidence < .25f)
                change.remaining = 0;
            if (!change.remaining)
                return;
            if (change.age < 512) {
                for (std::size_t i = H; i < N; ++i) {
                    float avg = 0;
                    for (std::size_t j = 0; j < 8; ++j)
                        avg += mic[i - j];
                    const float low = square(avg / 8.f);
                    change.smoothed += low;
                    change.total += square(mic[i]);
                    change.difference += square(mic[i] - mic[i - 1]);
                    if (change.age + i - H < 128)
                        change.initial += low;
                }
                change.render_low += e.low_render * (float(H) / 512.f);
            }
            if (support || moving || std::max(lag, anchor) - std::min(lag, anchor) > 32 || confidence < .40f)
                change.displaced = true;
            change.age += H;
            // An abrupt local onset can also have a bad first projection.
            // Verify that the old path is still overpredicting after 32 ms
            // before overriding the established double-talk detector.
            if (change.age == 512 && !moving && !support && estimate_error >= -.20f * estimate_power)
                change.remaining = 0;
        }

        // During broadband motion do not reuse the previous room's local
        // confidence. Protect a displaced onset for 200 ms. Renew it only
        // on persistent low-band excess in the better prediction error.
        float change_voice_gain(const evidence& e, float weight) noexcept {
            if (!change.remaining)
                return 0;
            float concentration = e.residual_low;
            if (weight > 0) {
                float low = 0, total = 0;
                for (std::size_t k = 0; k <= H; ++k) {
                    const float p = power(short_path.residual[k]);
                    if (k < H / 8)
                        low += p;
                    total += p;
                }
                concentration = low / (total + 1.e-10f);
            }
            change.residual_low += (H == 128 ? .20f : .36f) * (concentration - change.residual_low);
            change.voice      = tick(change.voice);
            const float onset = change.smoothed / (change.total + 1.e-10f);
            // A bass-heavy reflection can dominate a quiet hop. Check
            // for energy from the first 8 ms and sustained level relative
            // to the last 250 ms. The difference power tests spectral tilt
            // independently of the low-band share.
            // Allow 3 dB less low-band power in the first 8 ms than
            // across the complete onset.
            constexpr float onset_share = .15f;
            const bool      present     = change.initial > 128.f * .5f * onset_share * change.baseline;
            const float     expected    = float(std::min<std::size_t>(512, change.age)) * change.baseline;
            if (change.age < 512) {
                const bool early = change.age >= 256 && (confidence < .55f || change.displaced);
                if (early && present && change.total > .36f * expected && change.difference < .70f * change.total)
                    return unit((onset - .30f) * 16.f);
                return 0;
            }
            // Test sustained power in the onset band itself. Requiring
            // broadband power here can discard a quiet, strongly voiced
            // onset even after the early evidence agreed.
            if (change.displaced && change.age <= 1024 && present && change.smoothed > onset_share * expected
                && change.difference < .8f * change.total && onset > .15f + .45f * change.render_low)
                change.voice = 3200;
            // Protect an onset on the first likely speech frame. A single
            // bass-heavy reflection can also spike for a frame. Require
            // persistent concentration, or evidence on the next frame that
            // subtracting the early echo has exposed a low-band source.
            const auto concentrated = [&](float share) { return share > .72f && share > e.low_render + .24f; };
            if (change.age < 1024)
                return change.voice ? 1.f : 0.f;
            const bool attack = change.displaced && concentrated(concentration) && change.residual_low > .50f
                                && (e.ratio > .25f || e.related < .80f);
            const bool confirmed = change.onset_pending && concentration > .60f && concentration > e.low + .30f;
            if (concentrated(change.residual_low) || confirmed || (attack && change.residual_low > .61f))
                change.voice = 3200;
            change.onset_pending = attack;
            // Until confirmation, scale the first frame by the contrast
            // between the residual and microphone low-frequency shares.
            const float provisional = attack ? unit(4.f * (concentration - e.low)) : 0.f;
            return change.voice ? 1.f : provisional;
        }

        void follow_room(const evidence& e) noexcept {
            // The new lag may take several frames to settle. When the
            // old peak disappears, protect an onset concentrated below
            // 1 kHz against a broadband render for up to 150 ms.
            const auto k        = history - anchor;
            const bool detached = square(cross[k]) < .09f * energy[k] * frame_power;
            low_hold            = tick(low_hold);
            if (e.broadband && (moving || (anchored >= lock_time && detached)) && e.ratio > .32f
                && e.mic > H * H * 1.e-5f && e.low_render < .38f && e.similarity > .72f && e.low > .46f
                && e.low > e.low_render + .15f)
                low_hold = 2400;
            // A provisional displacement can start the short predictor.
            // Keep the room detector's spectral excess veto here too. A
            // new voice can briefly move the correlation peak on its own.
            const bool displaced = anchored >= lock_time && detached && confidence > .4f
                                   && std::max(lag, anchor) - std::min(lag, anchor) >= 32 && e.ratio > .5f
                                   && e.similarity > .61f && e.excess <= .12f && e.mic > H * H * 2.e-6f;
            track_change(e);
            short_path.hold = displaced || support ? 3200 : tick(short_path.hold);
            change_voice    = tick(change_voice);
            // With colored playback, a decorrelated frame alone is
            // common after a move. Require excess above the reference
            // envelope or an unusually strong independent residual peak.
            const bool distinct    = e.excess > (H == 128 ? .012f : .035f) && (e.related < .8f || e.similarity < .8f);
            const bool excess_peak = e.peak > 2.f && e.excess > .005f;
            const bool peak        = excess_peak || (e.peak > 6.f && e.similarity < .78f);
            // Speech can start before the new lag is confirmed. Two
            // consecutive peaks with independent energy preserve the
            // normal speech gain for 64 ms. Still cap amplified bins.
            peak_hold     = excess_peak && previous_peak ? 1024 : tick(peak_hold);
            previous_peak = excess_peak;
            // A single narrowband echo peak during displacement can
            // masquerade as speech. Confirm ambiguous peaks with a
            // second cue within 64 ms before starting the longer hold.
            change_pending = tick(change_pending);
            if ((moving || support) && e.mic > H * H * 4.e-6f && e.ratio > .10f
                && (distinct || peak || e.excess > .08f)) {
                const bool shared = e.low_render > .5f && e.residual_low > .5f;
                if (!shared || e.excess > .12f || change_pending || change_voice)
                    change_voice = 4000;
                // A peak relative to a nearly empty bin alone is
                // insufficient to arm confirmation on the next frame.
                if (distinct || e.ratio > 1.f || e.excess > .025f || e.peak > 6.f)
                    change_pending = 1024;
            }
        }

        // Fit the part of the residual still correlated with the render
        // during a move. Use only previous frames to estimate the transfer,
        // regularize on reference peaks and fade out oversized estimates.
        void subtract_echo(std::size_t k, float& re, float& im) noexcept {
            const auto      x      = reference[k];
            auto&           c      = echo_cross[k];
            float&          px     = history_power[k];
            constexpr float memory = H == 128 ? .94f : .88f;
            const float     scale  = px + envelope[k] + .0001f * H;
            const float     a = c.re / scale, b = c.im / scale;
            const float     er = a * x.re - b * x.im, ei = a * x.im + b * x.re;
            const float     g = .8f * unit(2.f - (square(er) + square(ei)) / (square(re) + square(im) + .0001f * H));
            c.re              = memory * c.re + re * x.re + im * x.im;
            c.im              = memory * c.im + im * x.re - re * x.im;
            px                = memory * px + power(x);
            re -= g * er;
            im -= g * ei;
        }

        // During reacquisition, retain bins with energy unexplained by
        // the aligned render. Keep subtracting the signed early reflection.
        float recovery_gain(const evidence& e, std::size_t k, float gain, float candidate, float floor,
                            float onset) const noexcept {
            if (change.remaining) {
                // Taper the onset mask around 1 kHz. Allow independent
                // energy beyond the echo envelope in any band.
                const float low   = onset * unit(2.5f - 16.f * float(k) / float(H));
                const float novel = unit((e.excess - .05f) * 10.f) * unit((.9f - e.related) * 7.f)
                                    * unit(2.f * candidate / (candidate + envelope[k] + 1.e-6f));
                return floor + std::max(low, novel) * (1.f - floor);
            }
            if (moving && e.ratio > .12f) {
                const float likely = unit(1.65f * candidate / (candidate + .025f * envelope[k] + H * 4.e-7f));
                gain               = change_voice ? std::max(floor, std::sqrt(likely)) : floor;
            }
            else if (moving && change_voice && e.peak > .25f)
                gain = 1.f;
            if (low_hold && e.ratio > .12f && k <= H / 6)
                gain = std::max(gain, unit(4.f - 24.f * float(k) / float(H)));
            return gain;
        }

        // Predict the complete hop with frozen coefficients. Updating first
        // would let the filter fit the very speech we want to preserve.
        float early_weight(const evidence& e) noexcept {
            const bool fast = change.remaining != 0;
            if (!moving && !short_path.hold && !fast) {
                short_path.age = 0;
                return 0;
            }
            // For the first 64 ms a broadband frame can give a better
            // lag than the tracker, whose history includes the old room.
            auto  arrival = lag;
            float gain    = path;
            if (fast && change.age <= 1024) {
                float       best   = .12f * frame_power;
                const float margin = .03f * (*std::max_element(energy.begin(), energy.end())) + .0001f;
                for (std::size_t k = 0; k <= history; ++k) {
                    const float score = square(cross[k]) / (energy[k] + margin);
                    if (score > best) {
                        best    = score;
                        arrival = history - k;
                        gain    = std::clamp(cross[k] / (energy[k] + margin), -2.f, 2.f);
                    }
                }
            }
            constexpr auto taps = early_path::taps;
            // The first peak can be a secondary reflection. Allow correction
            // during acquisition, then keep the learned impulse through speech.
            if (short_path.age < 4800 && arrival != short_path.delay && (fast || confidence > .44f))
                short_path.age = 0;
            if (!short_path.age) {
                short_path.delay = arrival;
                short_path.impulse.fill(0);
                short_path.impulse[taps - 1] = gain;
            }
            else
                std::copy(short_path.error.begin() + H, short_path.error.end(), short_path.error.begin());

            // Truncate the late taps at the edge of the render history.
            constexpr std::size_t early        = 384; // 24 ms on broadband playback
            const auto            length       = std::min(fast ? early : taps, history + 1 - short_path.delay);
            const auto            offset       = history + 2 - short_path.delay - length;
            const auto            first        = short_path.age ? H : 0;
            auto*                 coefficients = short_path.impulse.data() + taps - length;
            for (std::size_t i = first; i < N; ++i) {
                const auto* x          = render.data() + offset + i;
                float       prediction = 0;
                for (std::size_t j = 0; j < length; ++j)
                    prediction += coefficients[j] * x[j];
                short_path.error[i] = mic[i] - prediction;
            }
            // Regularized normalized LMS on pre-emphasized inputs. Skip the
            // first sample on restart because its predecessor is unavailable.
            // The shorter fit needs less whitening. Reduce the step
            // after initial alignment to limit drift during double talk.
            std::array<float, early + N> filtered;
            if (fast) {
                for (std::size_t j = 0; j < length + N - 1; ++j)
                    filtered[j] = render[offset + j] - .55f * render[offset + j - 1];
            }
            const float* training = fast ? filtered.data() : whitened.data() + offset;
            for (std::size_t i = std::max<std::size_t>(first, 1); i < N; ++i) {
                const auto* x    = training + i;
                float       norm = .004f, delta = mic[i] - (fast ? .55f : .95f) * mic[i - 1];
                for (std::size_t j = 0; j < length; ++j) {
                    norm += x[j] * x[j];
                    delta -= coefficients[j] * x[j];
                }
                const float rate = fast ? (short_path.age < 1000 ? .28f : .05f) : (short_path.age < 2000 ? .55f : .24f);
                const float step = rate * delta / norm;
                for (std::size_t j = 0; j < length; ++j)
                    coefficients[j] += step * x[j];
                ++short_path.age;
            }
            // On narrowband playback a weak lag estimate can warm
            // the predictor, but needs confirmation before reaching the send.
            if (!fast && !moving && confidence < .4f)
                return 0;
            analyze(short_path.error.data(), short_path.residual);
            float sum = 0;
            for (auto y : short_path.residual)
                sum += power(y);
            // Fade in only when this prediction beats both the microphone
            // and the long filter on the same overlap-add frame.
            const float best = std::min(e.mic, e.error);
            return unit(4.f * (best - sum) / (best + 1.e-6f));
        }

        bool suppress() noexcept {
            const auto e = measure();
            if (confidence > .45f || (confidence > .30f && e.similarity > .77f))
                echo_hold = learned ? 2400 : H;
            else
                echo_hold = tick(echo_hold);
            const bool disrupted = update_model(e);
            float      weight = 0, onset = 0;
            if constexpr (Adaptive) {
                observe_change(e, disrupted);
                follow_room(e);
                weight = early_weight(e);
                onset  = change_voice_gain(e, weight);
            }
            float echo = echo_hold ? 1.f : unit((confidence - .33f) * 6.f);
            if (!learned && e.similarity < .88f)
                echo *= unit((confidence - .35f) * 7.f);
            float      local = local_confidence(e);
            const bool voice = protect_voice(e);
            if (moving && change_voice && e.ratio > .12f)
                local = 1;
            if (voice && e.error > H * H * 1.e-6f)
                local = 1;

            // Prefer the linear residual unless subtraction is making things
            // worse. Bootstrap with a bounded, signed single-reflection fit.
            // With early voice evidence, use a partial prediction as soon
            // as it reduces error, before the tighter convergence test.
            const bool      stale          = moving || (low_hold && e.ratio > 1.1f);
            const float     early          = (voice || stale) ? unit((.96f - e.ratio) * 2.f) : 0.f;
            const float     use_model      = learned && !stale ? unit((2.f - e.ratio) * 2.f) : early;
            const float     direct_gain    = unit((confidence - .23f) * 6.f) * path;
            const float     budget         = std::min(leakage, .05f);
            const float     near           = unit((e.excess - .06f) * 4.f);
            constexpr float noise          = H * 4.e-7f;
            float           ambient        = 0;
            bool            overpredicting = false;
            if constexpr (Adaptive) {
                // Even a confident echo-only frame can contain steady
                // high-frequency noise where the render has little
                // energy. Account for that floor only without local cues.
                if (!voice && local == 0 && echo_hold && confidence > .45f && e.similarity > .75f)
                    ambient = H * .0625f * std::min(mic_floor, 1.e-5f);
                // A shifted narrowband echo can briefly look like local
                // speech. Only override when subtraction makes it worse.
                // Check against both powers so a tiny estimate during
                // strong local speech cannot satisfy the test by itself.
                overpredicting = !voice && !moving && anchored >= lock_time && e.low_render > .5f
                                 && e.residual_low > .45f && e.ratio > 1.f && e.related > .6f && confidence > .20f
                                 && estimate_error < -.25f * std::max(error_power, estimate_power);
                const bool lost = !moving && anchored >= lock_time && !change.remaining && e.low_render > .5f
                                  && e.residual_low > .45f && e.ratio > .30f && e.related > .5f;
                weak_speech.observe(e.ratio < .12f && reliable >= 5400, lost, anchor, render, whitened, mic, error);
            }
            for (std::size_t k = 0; k <= H; ++k) {
                const auto  d = input[k], r = residual[k], x = reference[k];
                const float blend = unit((power(d) / (square(direct_gain) * power(x) + 1e-9f) - .25f) * 2.f);
                float       re    = use_model * r.re + (1.f - use_model) * (d.re - blend * direct_gain * x.re);
                float       im    = use_model * r.im + (1.f - use_model) * (d.im - blend * direct_gain * x.im);
                if constexpr (Adaptive) {
                    if (weight > 0) {
                        re += weight * (short_path.residual[k].re - re);
                        im += weight * (short_path.residual[k].im - im);
                    }
                    if (moving)
                        subtract_echo(k, re, im);
                }
                const float candidate = re * re + im * im;
                const float floor     = std::max(.007f, std::sqrt(noise / (noise + ambient + .6f * envelope[k])));
                const float mask =
                    (candidate + noise) / (candidate + noise + 2.f * budget * envelope[k] * (1.f - near));
                // During voice acquisition, allow a little more attenuation
                // in bins explained by a confident early echo estimate.
                const float startup = voice && echo_hold && confidence > .35f ? .93f + .07f * mask : .98f + .02f * mask;
                float       retain  = learned ? std::max(mask, .87f * unit((e.peak - .25f) * 4.f)) : startup;
                if constexpr (Adaptive) {
                    // A cold clip can contain the previous room's echo
                    // before its reference arrives. Limit the initial hold
                    // once playback aligns, unless a voice was detected.
                    if (e.broadband && !learned && !voice && !observed_silence && since_render <= history
                        && confidence > .30f && e.similarity > .60f)
                        retain = std::min(.75f, retain);
                }
                if (voice && learned)
                    retain = std::max(.95f, retain);
                float gain = 1.f - echo * (1.f - std::max(floor, local * retain));
                if constexpr (Adaptive) {
                    if (overpredicting && !peak_hold)
                        gain = floor;
                    gain = recovery_gain(e, k, gain, candidate, floor, onset);
                    // A temporary filter can win over the whole frame
                    // while adding energy in poorly excited bins. Do
                    // not amplify them during echo-only reacquisition.
                    if ((moving || support || overpredicting) && e.low_render > .5f && !change_voice && !voice
                        && onset == 0 && candidate > power(d))
                        gain *= std::sqrt(power(d) / candidate);
                }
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
            noise_supported = resume = reliable = near_hold = 0;
            leakage                                         = 1;
            estimate_power = error_power = estimate_error = 0;
            recovery                                      = 3200;
        }

        bool relocating() const noexcept {
            return moving != 0;
        }

        // A smoothed lag can outlive the playback that established it.
        // Require a matching sign and a substantial correlation on the
        // latest frame as well before learning an amplified quiet echo.
        bool echo_aligned() const noexcept {
            const auto k = history - lag;
            return confidence > .4f && cross[k] * path > 0 && square(cross[k]) > .16f * energy[k] * frame_power;
        }

        bool trained() const noexcept {
            return learned && recovery == 0;
        }

        void reset() noexcept {
            // Spectra and scratch arrays are completely overwritten each hop.
            change   = {};
            paused   = 0;
            inverted = previous_peak = false;
            anchored = pending = support = peak_hold = 0;
            anchor = moving = change_voice = change_pending = low_hold = 0;
            if constexpr (Adaptive) {
                short_path.age = short_path.hold = 0;
                weak_speech.reset();
            }
            noise_supported  = 0;
            observed_silence = render_quiet = false;
            recent_mic = mic_floor = render_peak = 0;
            model_mix = since_render = voice_hold = resume = 0;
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
            frame_power = mic_power = previous_mic = confidence = path = 0;
        }

        bool process(const std::array<float, 2 * H>& in, const std::array<float, 3 * H>& stages, block& out) noexcept {
            // Until the room has been learned, a tentative compressor can
            // make ordinary echo look louder than the expected return.
            // Crossfade the detector from raw to modeled render over 200 ms.
            constexpr std::size_t fade = 3200;
            if constexpr (Adaptive) {
                if (reliable > 5400 || model_mix)
                    model_mix = std::min(fade, model_mix + H);
            }
            std::copy(render.begin() + H, render.end(), render.begin());
            std::copy(whitened.begin() + H, whitened.end(), whitened.begin());
            for (std::size_t i = 0; i < H; ++i) {
                mic[i]       = mic[i + H];
                error[i]     = error[i + H];
                mic[i + H]   = in[2 * i + 1];
                error[i + H] = stages[3 * i + 1];
                float x      = in[2 * i];
                if constexpr (Adaptive) {
                    const float weight = float(model_mix) / float(fade);
                    x                  = (1.f - weight) * x + weight * stages[3 * i];
                }
                render[history + H + 1 + i]   = x;
                whitened[history + H + 1 + i] = x - .95f * render[history + H + i];
            }
            if constexpr (Adaptive)
                track_acquisition();
            track();
            if constexpr (Adaptive)
                weak_speech.track(cross);
            analyze(render.data() + history + 1 - lag, reference);
            analyze(mic.data(), input);
            analyze(error.data(), residual);
            bool local = suppress();
            synthesize(out);
            if constexpr (Adaptive)
                local = weak_speech.send(render, mic, out) || local;
            if (queued)
                out = direct;
            queue_direct();
            return local;
        }
    };

} // namespace echo_eval

#endif // CAT_AF_TOOLS_ECHO_EVAL_SELECTIVE_H
