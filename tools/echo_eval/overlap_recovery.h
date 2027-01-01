//
// Copyright 2026 Timothy Place
//
// Weak local speech during a change of the dominant echo delay.

#ifndef CAT_AF_TOOLS_ECHO_EVAL_OVERLAP_RECOVERY_H
#define CAT_AF_TOOLS_ECHO_EVAL_OVERLAP_RECOVERY_H

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace echo_eval {

    // When both sources occupy the same band, spectral peaks alone cannot
    // tell us whether the new room accounts for the microphone signal.
    // Test a short causal room fit once, on loss of a previously good fit.
    template <std::size_t H, std::size_t History>
    class overlap_recovery {
        static constexpr std::size_t duration = 24000, attack = 1600;
        static constexpr std::size_t span = 512, taps = 512, lead = 64, stride = 4;
        using samples = std::array<float, span>;
        using filter  = std::array<float, taps>;
        using rows    = std::array<float, span / stride>;
        using history = std::array<float, History + 2 * H + 1>;
        static_assert(span >= 2 * H && span % H == 0 && H % stride == 0);
        static_assert(History >= span + taps);

        samples     onset{};
        filter      impulse{};
        std::size_t captured{}, skip{}, old_delay{}, delay{}, remaining{};
        float       mic_energy{}, residual_energy{}, normal_energy{}, mix{};
        float       prediction_power{}, innovation_power{}, correlation{};
        bool        armed{};

        static float dot(const float* x, const float* y, std::size_t n) noexcept {
            float sum = 0;
            for (std::size_t j = 0; j < n; ++j)
                sum += x[j] * y[j];
            return sum;
        }

        // A broad tail plus a strong, localized reflection. Keep 4 ms
        // ahead of the peak so a secondary tap can win the lag search.
        static filter weights() noexcept {
            filter w{};
            for (std::size_t j = 0; j < taps; ++j) {
                const float d = std::abs(float(taps - 1 - lead) - float(j));
                w[j]          = std::exp(-d / 120.f) + 16.f * std::exp(-d / 2.f);
            }
            return w;
        }

        inline static const auto prior = weights();

        // X contains one render history per observation, W the diagonal
        // tap powers. Solve (X W X' + lambda I) a = mic by conjugate
        // gradients without allocating a dense matrix. The fitted impulse
        // is W X' a. Normalize the quadratic cost mic' a by mean expected
        // echo power and measured mic energy to remove level dependence.
        float fit(const float* x, float loading) noexcept {
            const auto n = (span - skip) / stride;
            x += skip;
            rows  r{}, direction{}, projected{};
            float trace = 0;
            for (std::size_t i = 0; i < n; ++i) {
                r[i] = direction[i] = onset[skip + i * stride];
                const auto* b       = x + i * stride;
                for (std::size_t j = 0; j < taps; ++j)
                    trace += b[j] * b[j] * prior[j];
            }
            const float mean   = trace / float(n);
            const float energy = dot(r.data(), r.data(), n);
            impulse.fill(0);
            if (mean < 1.e-6f || energy < float(n) * 1.e-6f)
                return 0;
            float cost = 0, rr = energy;
            for (int k = 0; k < 16 && rr > 1.e-8f * energy; ++k) {
                filter delta{};
                for (std::size_t i = 0; i < n; ++i) {
                    const auto* b = x + i * stride;
                    for (std::size_t j = 0; j < taps; ++j)
                        delta[j] += b[j] * direction[i];
                }
                for (std::size_t j = 0; j < taps; ++j)
                    delta[j] *= prior[j];
                for (std::size_t i = 0; i < n; ++i)
                    projected[i] = dot(x + i * stride, delta.data(), taps) + loading * mean * direction[i];
                const float denom = dot(direction.data(), projected.data(), n);
                if (!(denom > 0))
                    return 0;
                const float step = rr / denom;
                cost += step * rr;
                for (std::size_t j = 0; j < taps; ++j)
                    impulse[j] += step * delta[j];
                for (std::size_t i = 0; i < n; ++i)
                    r[i] -= step * projected[i];
                const float next = dot(r.data(), r.data(), n);
                for (std::size_t i = 0; i < n; ++i)
                    direction[i] = r[i] + next / rr * direction[i];
                rr = next;
            }
            const float score = cost * mean / energy;
            return std::isfinite(score) ? score : 0.f;
        }

        // The lag tracker's history still includes the old room. Search
        // only the first 32 ms of the new signal, including alternate
        // reflections. Any plausible echo-only fit vetoes the override.
        bool acquire(const history& render, const history& whitened) noexcept {
            constexpr auto start = history{}.size() - span;
            constexpr auto last  = start - taps + lead;
            samples        high{};
            for (std::size_t i = skip + 1; i < span; ++i)
                high[i] = onset[i] - .95f * onset[i - 1];
            const float                 power = dot(high.data(), high.data(), span);
            std::array<float, last + 1> scores{};
            for (std::size_t d = 0; d <= last; ++d) {
                const auto* x = whitened.data() + start - d;
                const float c = dot(x + skip, high.data() + skip, span - skip);
                scores[d]     = c * c / (dot(x + skip, x + skip, span - skip) + .0001f);
            }
            for (int i = 0; i < 3; ++i) {
                const auto best = std::max_element(scores.begin(), scores.end());
                const auto d    = std::size_t(best - scores.begin());
                if (i == 0) {
                    if (*best < .12f * power || d < lead || std::max(d, old_delay) - std::min(d, old_delay) < 32)
                        return false;
                    delay = d - lead;
                }
                const auto* x = render.data() + start - (std::max(d, lead) - lead) - (taps - 1);
                if (!(fit(x, .0036f) > 3.f))
                    return false;
                std::fill(scores.begin() + (d > 32 ? d - 32 : 0), scores.begin() + std::min(d + 33, scores.size()),
                          0.f);
            }
            // Use the existing one-hop lookahead and heavier loading for
            // the initial prediction to avoid fitting the local voice.
            const auto* x = render.data() + start - delay - (taps - 1);
            return fit(x, .65f) > 0;
        }

      public:
        void reset() noexcept {
            armed    = false;
            captured = remaining = 0;
        }

        void observe(bool fitted, bool disrupted, std::size_t anchor, const history& render, const history& whitened,
                     const float* mic, const float* error) noexcept {
            const bool start = armed && disrupted;
            armed            = fitted;
            if (remaining || (!captured && !start))
                return;
            if (!captured) {
                old_delay = anchor;
                // A move can split a hop. Exclude the quiet prefix of
                // the old residual from the lag search and both fits,
                // or two successive rooms can look like a second voice.
                const float floor = .04f * dot(error, error, H) / H;
                skip              = 0;
                while (skip < H && error[skip] * error[skip] < floor)
                    ++skip;
                skip             = (skip + stride - 1) / stride * stride;
                prediction_power = innovation_power = correlation = 0;
            }
            // Even independent voices can briefly align at another lag.
            // At a real displacement the old prediction disappears from
            // the mic, so its negative must be present in the residual.
            for (std::size_t i = 0; i < H; ++i) {
                const float estimate = mic[i] - error[i];
                prediction_power += estimate * estimate;
                innovation_power += error[i] * error[i];
                correlation += estimate * error[i];
            }
            std::copy_n(mic, H, onset.begin() + captured);
            captured += H;
            if (captured == span) {
                captured = 0;
                if (correlation < -.5f * prediction_power && correlation < -.25f * innovation_power
                    && acquire(render, whitened)) {
                    remaining = duration;
                    mix = mic_energy = residual_energy = normal_energy = 0;
                }
            }
        }

        // Subtract the predicted echo at the normal one-hop delay.
        // Train afterwards on pre-emphasized samples. Retire the temporary
        // path on convergence or a bad prediction, and always by 1.5 s.
        bool send(const history& render, const float* mic, std::array<float, H>& out) noexcept {
            if (!remaining)
                return false;
            const auto*          x = render.data() + History + 1 - delay - (taps - 1);
            std::array<float, H> err{};
            for (std::size_t i = 0; i < H; ++i)
                err[i] = mic[i] - dot(x + i, impulse.data(), taps);
            const float memory = H == 128 ? .8f : .64f;
            const auto  input  = dot(mic, mic, H);
            const auto  error  = dot(err.data(), err.data(), H);
            mic_energy         = memory * mic_energy + input;
            residual_energy    = memory * residual_energy + error;
            normal_energy      = memory * normal_energy + dot(out.data(), out.data(), H);
            if (!(residual_energy < mic_energy) || !(error <= 4.f * input)) {
                remaining = 0;
                return false;
            }
            bool        stop = remaining <= H || residual_energy < .05f * mic_energy;
            const float rate = remaining > duration - attack ? .20f : .07f;
            for (std::size_t i = 1; i < H; ++i) {
                filter b;
                for (std::size_t j = 0; j < taps; ++j)
                    b[j] = x[i + j] - .95f * x[i + j - 1];
                const float r    = mic[i] - .95f * mic[i - 1] - dot(b.data(), impulse.data(), taps);
                const float step = rate * r / (.005f + dot(b.data(), b.data(), taps));
                for (std::size_t j = 0; j < taps; ++j)
                    impulse[j] += step * b[j];
            }
            // Once the normal send recovers, avoid replacing a quieter
            // signal with a louder residual. Keep the temporary path if
            // the normal send is still nearly muted or contains more
            // power. Smooth both decisions over the same interval.
            float weight = 1.f;
            if (remaining <= duration - attack) {
                const float ratio = normal_energy / (residual_energy + 1.e-9f);
                weight            = std::clamp(std::max(1.f - 4.f * ratio, ratio - .5f), 0.f, 1.f);
            }
            // A sudden fall in the residual after acquisition can
            // mean speech ended. Fade toward the normal send when it
            // rejects more echo. Retire after two quiet 8 ms segments
            // if the temporary path is explaining the microphone.
            constexpr std::size_t segment = 128;
            for (std::size_t i = 0; i < H; i += segment) {
                float       target = stop ? 0.f : 1.f;
                const float power  = dot(err.data() + i, err.data() + i, segment);
                if (!stop && remaining <= duration - attack && dot(out.data() + i, out.data() + i, segment) < power) {
                    const float recent = (1.f - memory) * residual_energy * float(segment) / H;
                    target             = std::clamp(4.f * (power / (recent + 1.e-9f) - .15f), 0.f, 1.f);
                    if (target == 0 && mix == 0 && power < .15f * dot(mic + i, mic + i, segment))
                        stop = true;
                }
                target *= weight;
                for (std::size_t j = 0; j < segment; ++j) {
                    const float fade = std::min(1.f, float(j + 1) / 32.f);
                    out[i + j] += (mix + fade * (target - mix)) * (err[i + j] - out[i + j]);
                }
                mix = target;
            }
            remaining = stop ? 0 : remaining - H;
            return true;
        }
    };

} // namespace echo_eval

#endif // CAT_AF_TOOLS_ECHO_EVAL_OVERLAP_RECOVERY_H
