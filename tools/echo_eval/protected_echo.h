//
// Copyright 2026 Timothy Place
//
// Experimental 16 kHz mono echo processor. Input and output are normalized floats.

#ifndef CAT_AF_TOOLS_ECHO_EVAL_PROTECTED_ECHO_H
#define CAT_AF_TOOLS_ECHO_EVAL_PROTECTED_ECHO_H

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "cat_af/canceller.h"
#include "cat_af/residual_suppressor.h"
#include "echo_paths.h"
#include "selective.h"

namespace echo_eval {

    enum class protection { detect, combined };

    enum class onset { original, release, protect };

    struct events {
        std::uint32_t invalid_input{}, model_faults{}, send_faults{}, dry_hops{}, projections{};
        std::uint32_t tap_projections{}, nonfinite{}, local_hops{}, release_hops{};
        float         main_peak{}, shadow_peak{}, send_peak{}, raw_send_peak{};
    };

    // A fault discards the entire hop. Never feed a rejected prediction into the
    // suppressor. A delayed dry hop covers the suppressor's priming interval too.
    template <std::size_t H, bool Selective = false, bool Adaptive = false>
    class processor {
        static_assert(H == 128 || H == 256);
        static_assert(!Adaptive || Selective);
        // At 256 samples (16 ms) the prior band is inactive. The longer
        // model changes the number of partitions, with uniform initial variance.
        static constexpr std::size_t parts = H == 128 ? 16 : (Selective ? 12 : 4);
        using C = cat_af::canceller<float, 1, 1, H, parts, cat_af::kalman, cat_af::no_prewhitening, cat_af::no_guard, 2,
                                    cat_af::kalman_policy::normalized>;
        using S = cat_af::residual_suppressor<float, 1, 1, H, 8>;
        using block = std::array<float, H>;
        struct unused {};
        static constexpr auto                                              spec   = C::spec_type::echo(16000);
        const C                                                            filter = *C::from_spec(spec);
        std::conditional_t<Selective, selective_send<H, Adaptive>, unused> selector{};
        const S suppressor = *S::from_spec(S::spec_type::echo(16000, H));
        std::conditional_t<Adaptive, echo_paths<H, C>, typename C::state> model{};
        typename C::workspace                                             cw{};
        std::conditional_t<Selective, unused, typename S::state>          ss{};
        std::conditional_t<Selective, unused, typename S::workspace>      sw{};
        std::array<float, 3 * H>                                          stages{};
        block                                                             dry{};
        bool                                                              prime{}, seen_render{};
        const protection                                                  policy;
        const onset                                                       response;
        // Cover the linear model. Search every delay on a subset of
        // microphone samples, then verify the best lag at full rate.
        static constexpr std::size_t   history = H == 128 ? 2048 : 1024;
        std::array<float, history + H> render{};
        float                          previous_mix{}, pending_mix{}, previous_release{}, pending_release{};
        std::size_t                    active_frames{}, release_hold{}, local_hold{};
        static constexpr std::size_t   confirm_quiet = 512; // 32 ms at 16 kHz
        std::size_t                    quiet_frames{};
        events                         stats{};

        static bool valid(float x) noexcept {
            return x >= -1 && x <= 1;
        }

        void restart() noexcept {
            if constexpr (Adaptive)
                model.reset(filter);
            else
                filter.reset(model);
            if constexpr (Selective)
                selector.reset();
            else
                suppressor.reset(ss);
            render.fill(0);
            quiet_frames  = 0;
            local_hold    = 0;
            active_frames = 0;
            previous_mix = pending_mix = previous_release = pending_release = 0;
            release_hold                                                    = 0;
            seen_render                                                     = false;
            prime                                                           = true;
        }

        // Parseval for a real 2H transform. The coefficients are the spectra
        // of zero-padded partitions. Count the two real endpoints only once.
        template <typename Bank>
        bool constrain(Bank& w) noexcept {
            float energy = 0;
            for (std::size_t j = 0; j < w.size(); j += H + 1) {
                for (std::size_t k = 0; k <= H; ++k) {
                    const auto z = w[j + k];
                    energy += (z.re * z.re + z.im * z.im) * ((k == 0 || k == H) ? 0.5f : 1.f);
                }
            }
            if (!std::isfinite(energy))
                return false;
            if (energy > float(H)) {
                const float scale = std::sqrt(float(H) / energy);
                for (auto& z : w) {
                    z.re *= scale;
                    z.im *= scale;
                }
                ++stats.projections;
            }
            return true;
        }

        template <typename V>
        static bool powers(const V& v) noexcept {
            return std::all_of(v.begin(), v.end(), [](float a) { return std::isfinite(a) && a >= 0; });
        }

        const C& predictor() const noexcept {
            if constexpr (Selective) {
                // Change only the noise floor used for adaptation. Both designs
                // share the same state and partition prior across transitions.
                static const C guarded = *C::from_spec(spec.with_transient_floor(4.f));
                if (selector.trained())
                    return guarded;
            }
            return filter;
        }

        bool quiet_reference(const std::array<float, 2 * H>& in) const noexcept {
            float ref = 0, mic = 0;
            for (std::size_t i = 0; i < H; ++i) {
                ref += in[2 * i] * in[2 * i];
                mic += in[2 * i + 1] * in[2 * i + 1];
            }
            return ref < H * 1.e-4f && (mic > H * 1.e-4f || selector.relocating()) && mic > 4.f * ref;
        }

        // Seed the first hop. A loud mic during quiet playback may
        // be local speech, but an amplified echo can also maintain
        // this ratio indefinitely. Only use lag evidence gathered
        // during quiet playback. Keep the latched move guard intact.
        const C& adaptation(const C& design, const typename C::state& state,
                            const std::array<float, 2 * H>& in) const noexcept {
            if constexpr (Adaptive) {
                const bool latched = state.counters[0].latched;
                if (state.hops == 0 || (latched && !selector.relocating()))
                    return design;
                if (!latched && quiet_frames >= confirm_quiet && selector.echo_aligned())
                    return design;
                if (quiet_reference(in)) {
                    static const C frozen = *C::from_spec(spec.with_adapt(false));
                    return frozen;
                }
            }
            return design;
        }

        bool checked_prediction(const C& design, typename C::state& state, const std::array<float, 2 * H>& in,
                                std::array<float, 3 * H>& prediction) noexcept {
            const auto before = state.guard.projections;
            if (adaptation(design, state, in).run(state, cw, in, prediction) != H)
                return false;
            stats.tap_projections += state.guard.projections - before;
            if (state.guard.rejected != 0 || state.counters[0].non_finite || !powers(state.variance)
                || !powers(state.shadow.variance) || !powers(state.noise) || !powers(state.shadow_noise))
                return false;
            bool good = true;
            for (std::size_t i = 0; i < H; ++i) {
                const float a = prediction[3 * i + 2], b = cw.estimate[i];
                stats.main_peak   = std::max(stats.main_peak, std::abs(a));
                stats.shadow_peak = std::max(stats.shadow_peak, std::abs(b));
                if (!std::isfinite(a) || !std::isfinite(b))
                    ++stats.nonfinite;
                seen_render = seen_render || std::abs(in[2 * i]) > 1e-7f;
                good        = good && valid(a) && valid(b) && valid(prediction[3 * i + 1]) && valid(cw.residual[i]);
            }
            if (!good)
                return false;
            return policy == protection::detect || (constrain(state.filter) && constrain(state.shadow.filter));
        }

        const typename C::state& active() const noexcept {
            if constexpr (Adaptive)
                return model.active();
            else
                return model;
        }

        bool predict(const std::array<float, H * 2>& in) noexcept {
            if constexpr (Adaptive) {
                // Count time once per input hop, independently of how
                // many shaped paths and replacement filters run.
                quiet_frames = quiet_reference(in) ? std::min(confirm_quiet, quiet_frames + H) : 0;
                auto check   = [this](const C& design, typename C::state& state, const auto& ref, auto& out) {
                    return checked_prediction(design, state, ref, out);
                };
                return model.predict(filter, predictor(), in, stages, check, selector);
            }
            else
                return checked_prediction(predictor(), model, in, stages);
        }

        // Retain local evidence through the end of an onset. If a stale
        // estimate dominates the microphone and makes subtraction worse,
        // crossfade toward the delay-matched microphone for that hop.
        // A residual inconsistent with the learned echo can release the
        // receive guard without undoing linear cancellation or spectral gains.
        float sustained(const std::array<float, H * 2>& in) noexcept {
            float mic = 0, ref = 0, err = 0, estimate = 0;
            for (std::size_t i = 0; i < H; ++i) {
                const float x = in[2 * i], d = in[2 * i + 1], r = stages[3 * i + 1];
                ref += x * x;
                mic += d * d;
                err += r * r;
                estimate += stages[3 * i + 2] * stages[3 * i + 2];
            }
            const bool credible_local = mic > float(H) * 1e-5f && err > 0.35f * mic;
            const bool stale          = estimate > mic && err > 1.5f * mic;
            const bool keep           = local_hold > 0 && credible_local;
            local_hold                = local_hold > H ? local_hold - H : 0;
            if (credible_local && (err > 0.16f * ref || estimate < 0.10f * mic || keep || stale))
                release_hold = 2400;
            else
                release_hold = release_hold > H ? release_hold - H : 0;
            pending_release = release_hold > 0 ? 1.f : 0.f;
            return stale || keep ? 1.f : 0.f;
        }

        float match(const std::array<float, 2 * H>& in, float mic) const noexcept {
            // Recheck the two strongest lag candidates on every sample.
            // Two reflections can share the energy almost equally.
            float       peak = 0, second = 0;
            std::size_t winner = 0, other = 0;
            const auto  end = std::min(history, active_frames);
            for (std::size_t lag = 0; lag <= end; ++lag) {
                float cross = 0, power = 0;
                for (std::size_t k = 0; k < H / 8; ++k) {
                    const std::size_t j = 8 * k + (k % 8);
                    const float       x = render[history - lag + j];
                    cross += x * in[2 * j + 1];
                    power += x * x;
                }
                if (power > 1e-12f && cross * cross > second * power) {
                    second = cross * cross / power;
                    other  = lag;
                    if (second > peak) {
                        std::swap(peak, second);
                        std::swap(winner, other);
                    }
                }
            }
            float aa = 0, bb = 0, ab = 0, ad = 0, bd = 0;
            for (std::size_t j = 0; j < H; ++j) {
                const float a = render[history - winner + j], b = render[history - other + j], d = in[2 * j + 1];
                aa += a * a;
                bb += b * b;
                ab += a * b;
                ad += a * d;
                bd += b * d;
            }
            const float det = aa * bb - ab * ab;
            if (det > 1e-4f * aa * bb && det > 1e-18f)
                return (ad * ad * bb + bd * bd * aa - 2.f * ad * bd * ab) / (mic * det);
            return aa > 1e-12f ? ad * ad / (aa * mic) : 0.f;
        }

        // During acquisition a strong delayed render match argues for
        // echo. Lack of a match alone is insufficient to pass the local mic.
        float local_confidence(const std::array<float, H * 2>& in) noexcept {
            if (response == onset::original || !seen_render)
                return 0;
            if (active_frames >= 4000 || active().counters[0].latched) {
                return sustained(in);
            }
            std::copy(render.begin() + H, render.end(), render.begin());
            active_frames += H;
            float mic = 0, err = 0;
            for (std::size_t i = 0; i < H; ++i) {
                const float d = in[2 * i + 1], r = stages[3 * i + 1];
                render[history + i] = in[2 * i];
                mic += d * d;
                err += r * r;
            }
            if (mic < float(H) * 1e-5f || err < mic * 0.25f)
                return 0;
            const float best        = match(in, mic);
            const float uncertainty = std::clamp((err / mic - 0.25f) * 2.f, 0.f, 1.f);
            const float unrelated   = std::clamp((0.9f - best) * 6.f, 0.f, 1.f);
            const float confidence  = uncertainty * unrelated;
            if (confidence > 0.75f)
                local_hold = 4800;
            else
                local_hold = local_hold > H ? local_hold - H : 0;
            return confidence;
        }

        void protect(block& out, float confidence) noexcept {
            if (confidence > 0)
                ++stats.local_hops;
            const auto& c      = ss.counters[0];
            const float loss   = c.latched ? 1.f : c.guard;
            const float target = 0.9f * confidence;
            if (pending_release > 0 && loss < 1.f)
                ++stats.release_hops;
            if (target <= 0 && previous_mix <= 0 && (loss >= 1.f || (pending_release <= 0 && previous_release <= 0))) {
                previous_release = pending_release;
                return;
            }
            const float lift = loss > 0 ? 1.f / loss - 1.f : 0.f;
            for (std::size_t i = 0; i < H; ++i) {
                // Open in 2 ms, close over a hop. The two inputs are
                // delay matched and have already passed the range checks.
                const float t = std::min(
                    1.f,
                    float(i + 1) / (target > previous_mix || pending_release > previous_release ? 32.f : float(H)));
                const float mix     = (1.f - t) * previous_mix + t * target;
                const float release = (1.f - t) * previous_release + t * pending_release;
                out[i] *= 1.f + lift * (response == onset::release ? std::max(mix, release) : release);
                if (response == onset::protect)
                    out[i] = (1.f - mix) * out[i] + mix * dry[i];
            }
            previous_mix     = target;
            previous_release = pending_release;
        }

        bool send(const std::array<float, 2 * H>& in, block& out, bool rendered) noexcept {
            if constexpr (Selective) {
                if (selector.process(in, stages, out) && rendered)
                    ++stats.local_hops;
            }
            else {
                // Silence can produce a ratio close to one in the suppressor.
                // Do not let that counter arm the receive guard independently.
                if (!active().counters[0].latched)
                    ss.counters[0].converge_count = 0;
                if (suppressor.run(ss, sw, stages, out) != H || ss.counters[0].non_finite || !powers(ss.floor_power))
                    return false;
            }
            // Until the first render there is no acoustic echo. Avoid a transform
            // round trip of full-scale dry samples while keeping both stages warm.
            if (!rendered)
                out = dry;
            bool ok = true;
            for (float v : out) {
                stats.raw_send_peak = std::max(stats.raw_send_peak, std::abs(v));
                if (!std::isfinite(v))
                    ++stats.nonfinite;
                ok = ok && valid(v);
            }
            if (!ok)
                return false;
            if constexpr (!Selective) {
                if (rendered && response != onset::original)
                    protect(out, pending_mix);
            }
            return std::all_of(out.begin(), out.end(), valid);
        }

      public:
        explicit processor(protection how = protection::detect, onset mode = onset::protect) noexcept
        : policy(how)
        , response(mode) {
            reset();
        }
        void reset() noexcept {
            restart();
            prime = false;
            dry.fill(0);
            stats = {};
        }
        const events& counters() const noexcept {
            return stats;
        }
        auto reading() const noexcept {
            return C::reading(active());
        }

        void process(const std::array<float, H * 2>& in, block& out) noexcept {
            bool       fault    = true;
            const bool rendered = seen_render;
            if (!std::all_of(in.begin(), in.end(), valid))
                ++stats.invalid_input;
            else if (!predict(in))
                ++stats.model_faults;
            else if (!send(in, out, rendered))
                ++stats.send_faults;
            else {
                if constexpr (!Selective)
                    pending_mix = local_confidence(in);
                fault = false;
            }
            if (fault || prime) {
                out = dry;
                ++stats.dry_hops;
            }
            if (fault)
                restart();
            else
                prime = false;
            for (std::size_t i = 0; i < H; ++i)
                dry[i] = valid(in[2 * i + 1]) ? in[2 * i + 1] : 0.f;
            for (float y : out)
                stats.send_peak = std::max(stats.send_peak, std::abs(y));
        }
    };

} // namespace echo_eval

#endif // CAT_AF_TOOLS_ECHO_EVAL_PROTECTED_ECHO_H
