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
        static constexpr std::size_t lookahead = 128;
        using residual                         = std::array<float, H + lookahead>;
        using samples                          = std::array<float, span>;
        using filter                           = std::array<float, taps>;
        using rows                             = std::array<float, span / stride>;
        using frame                            = std::array<float, 2 * H>;
        using lags                             = std::array<float, History + 1>;
        using history                          = std::array<float, History + 2 * H + 1>;
        static_assert(H == 128 || H == 256);
        static_assert(span >= 2 * H && span % H == 0 && H % stride == 0);
        static_assert(History >= span + taps && span - H > 200);

        samples                     onset{};
        filter                      impulse{};
        std::array<float, span - H> prefix{};
        lags                        room{};
        std::size_t                 armed{}, captured{}, back{}, skip{}, old_delay{}, delay{}, remaining{}, quiet{};
        float                       prediction_power{}, innovation_power{}, correlation{};
        float                       mic_energy{}, residual_energy{}, normal_energy{}, mix{}, recent{};

        // The short fit can mistake late reverberation for a local source.
        // Use the lag detector's longer-term cross-correlation to check
        // how much of the learned room lies beyond the temporary path.
        float tail_fraction() const noexcept {
            if (old_delay + 2 * taps > History)
                return 1.f;
            const auto* x     = room.data() + History - old_delay - taps;
            const auto  early = dot(x, x, taps);
            return dot(x - taps, x - taps, taps) / (early + 1.e-9f);
        }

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

        // Several competing lags can come from independent talkers.
        // Check for a repeating render waveform at pitch periods of
        // 3 to 12.5 ms before treating them as aliases of one voice.
        static bool periodic(const float* x, std::size_t count) noexcept {
            for (std::size_t period = 48; period <= 200; ++period) {
                const auto  n      = count - period;
                const float cross  = dot(x, x + period, n);
                const float energy = dot(x, x, n) * dot(x + period, x + period, n);
                if (cross > 0 && cross * cross > .25f * energy)
                    return true;
            }
            return false;
        }

        // The lag tracker's history still includes the old room. Search
        // only the first 32 ms of the new signal, including alternate
        // reflections. Any plausible echo-only fit vetoes the override.
        bool acquire(const history& render, const history& whitened) noexcept {
            const auto start = render.size() - span - back;
            // Keep a predecessor for pre-emphasis, even at the furthest lag.
            const auto last = start - taps + lead;
            samples    high{};
            for (std::size_t i = skip + 1; i < span; ++i)
                high[i] = onset[i] - .95f * onset[i - 1];
            const float power = dot(high.data(), high.data(), span);
            // Reattach samples shifted out while collecting the onset.
            // reference[History] coincides with onset[0], so we can test
            // even those lags too distant for a full predictor.
            std::array<float, History + span> reference{};
            const auto                        count = span - 2 * H + back;
            std::copy_n(prefix.data(), count, reference.data());
            std::copy_n(whitened.data() + 1, whitened.size() - 1 - back, reference.data() + count);
            lags scores{};
            for (std::size_t d = 0; d <= History; ++d) {
                const auto* x = reference.data() + History - d;
                const float c = dot(x + skip, high.data() + skip, span - skip);
                scores[d]     = c * c / (dot(x + skip, x + skip, span - skip) + .0001f);
            }
            const auto  distance  = [](std::size_t a, std::size_t b) { return std::max(a, b) - std::min(a, b); };
            const auto  best      = std::max_element(scores.begin(), scores.end());
            const auto  lag       = std::size_t(best - scores.begin());
            const float strongest = *best;
            if (lag < lead || lag > last || !(power > 0) || strongest < .12f * power || distance(lag, old_delay) < 32)
                return false;

            // Late energy can make even an echo-only fit expensive.
            // A dominant reflection reduces this uncertainty. Bound the
            // correction for weak peaks: a second voice also weakens them.
            const float tail      = tail_fraction();
            const float coherence = std::max(strongest / power, 1.f / 3.f);
            // Reaching into the previous hop adds uncertainty about
            // which samples were recorded in the old room.
            const float floor     = 3.f * (1.f + float(back) / span);
            const float limit     = std::clamp(tail / (.04f * coherence), floor, 10.f);
            float       best_cost = 0;
            auto        chosen    = lag;
            for (int i = 0; i < 3; ++i) {
                const auto peak = std::max_element(scores.begin(), scores.begin() + last + 1);
                const auto d    = std::size_t(peak - scores.begin());
                if (i == 2 && *peak > .75f * strongest) {
                    const auto* winner = reference.data() + History - lag + skip;
                    if (*peak > .9f * strongest || periodic(winner, span - skip))
                        return false;
                }
                const auto* x    = render.data() + start - (std::max(d, lead) - lead) - (taps - 1);
                const float cost = fit(x, .0036f);
                if (!(cost > limit))
                    return false;
                // A stronger, later reflection can place the direct
                // sound before the first tap. Prefer a credible earlier
                // arrival when it explains the onset at lower cost.
                if (i == 0 || (d >= lead && d < chosen - lead && *peak >= .7f * strongest && cost < best_cost)) {
                    chosen    = d;
                    best_cost = cost;
                }
                std::fill(scores.begin() + (d > 32 ? d - 32 : 0), scores.begin() + std::min(d + 33, scores.size()),
                          0.f);
            }
            if (distance(chosen, old_delay) < 32)
                return false;
            delay = chosen - lead;
            // Use the existing one-hop lookahead and heavier loading for
            // the initial prediction to avoid fitting the local voice.
            const auto* x = render.data() + start - delay - (taps - 1);
            return fit(x, .65f) > 0;
        }

        // Find the first sample above the residual power floor in one hop.
        static std::size_t quiet_prefix(const float* error, float floor) noexcept {
            std::size_t i = 0;
            while (i < H && error[i] * error[i] < floor)
                ++i;
            return i;
        }

        void begin_capture(const history& whitened, const frame& mic, const frame& error) noexcept {
            // A partial move may trip the detector a hop late. If the
            // previous hop has a quiet prefix and a burst, recover its
            // tail. Otherwise exclude the current hop's quiet prefix
            // from both fits, training and the first replacement.
            const auto* current = error.data() + H;
            const float floor   = .04f * dot(current, current, H) / H;
            skip                = quiet_prefix(current, floor);
            back                = 0;
            const auto first    = quiet_prefix(error.data(), floor);
            if (first >= stride && first < H && skip < H) {
                back = (H - first) / stride * stride;
                skip = 0;
                std::copy_n(mic.data() + H - back, back, onset.data());
            }
            skip     = (skip + stride - 1) / stride * stride;
            captured = back;
            std::copy_n(whitened.data() + H + 1 - back, span - 2 * H + back, prefix.data());
            prediction_power = innovation_power = correlation = 0;
        }

        void train(const float* x, const frame& mic, std::size_t begin) noexcept {
            const float rate = remaining > duration - attack ? .20f : .015f;
            for (std::size_t i = begin + 1; i < H; ++i) {
                filter b;
                for (std::size_t j = 0; j < taps; ++j)
                    b[j] = x[i + j] - .9f * x[i + j - 1];
                const float r    = mic[i] - .9f * mic[i - 1] - dot(b.data(), impulse.data(), taps);
                const float step = rate * r / (.005f + dot(b.data(), b.data(), taps));
                for (std::size_t j = 0; j < taps; ++j)
                    impulse[j] += step * b[j];
            }
        }

        // Check the next 8 ms using the existing one-hop delay. Compare
        // with a slower estimate of speech power (64 ms), including an
        // allowance for residual echo that follows the mic level. After
        // a drop, require stronger evidence to reopen than to stay open.
        void blend(const frame& mic, const residual& err, std::array<float, H>& out, std::size_t begin, float weight,
                   bool stop) noexcept {
            constexpr std::size_t segment = 16;
            for (std::size_t i = 0; i < H; i += segment) {
                if (i + segment <= begin)
                    continue;
                const auto  first  = std::max(i, begin);
                const auto  end    = i + segment;
                const float energy = dot(err.data() + first, err.data() + first, end - first);
                recent += (energy - float(end - first) * recent) / 1024.f;
                float target = stop ? 0.f : weight;
                if (!stop && remaining <= duration - attack) {
                    const float ahead       = dot(err.data() + end, err.data() + end, lookahead);
                    const float input_power = dot(mic.data() + end, mic.data() + end, lookahead);
                    const float ratio       = ahead / (lookahead * recent + .075f * input_power + 1.e-9f);
                    if (ratio < (quiet ? .45f : .25f)) {
                        quiet += segment;
                        target = 0;
                        if (quiet >= 256)
                            stop = true;
                    }
                    else
                        quiet = 0;
                }
                for (std::size_t j = first; j < end; ++j) {
                    const float fade = float(j - first + 1) / float(end - first);
                    const float g    = mix + fade * (target - mix);
                    out[j] += g * (err[j] - out[j]);
                }
                mix = target;
            }
            remaining = stop ? 0 : remaining - H;
        }

      public:
        void reset() noexcept {
            room.fill(0);
            armed    = 0;
            captured = remaining = 0;
        }

        // About 1.5 s at either hop size. The ordinary lag tracker
        // intentionally forgets too quickly for this estimate.
        void track(const lags& cross) noexcept {
            constexpr float keep = H == 128 ? .995f : .990025f;
            for (std::size_t i = 0; i <= History; ++i)
                room[i] = keep * room[i] + cross[i];
        }

        void observe(bool fitted, bool disrupted, std::size_t anchor, const history& render, const history& whitened,
                     const frame& mic, const frame& error) noexcept {
            const bool start = armed && disrupted;
            // A move late in a hop can first give an intermediate error
            // ratio. Allow one such hop between a good fit and disruption.
            armed = fitted ? 2 : (armed ? armed - 1 : 0);
            if (remaining || (!captured && !start))
                return;
            if (!captured) {
                old_delay = anchor;
                begin_capture(whitened, mic, error);
            }
            // Even independent voices can briefly align at another lag.
            // At a real displacement the old prediction disappears from
            // the mic, so its negative must be present in the residual.
            for (std::size_t i = H; i < 2 * H; ++i) {
                const float estimate = mic[i] - error[i];
                prediction_power += estimate * estimate;
                innovation_power += error[i] * error[i];
                correlation += estimate * error[i];
            }
            const auto count = std::min(H, span - captured);
            std::copy_n(mic.data() + H, count, onset.begin() + captured);
            captured += count;
            if (captured == span) {
                captured = 0;
                if (correlation < -.5f * prediction_power && correlation < -.25f * innovation_power
                    && acquire(render, whitened)) {
                    remaining = duration;
                    quiet     = 0;
                    recent    = 0;
                    mix = mic_energy = residual_energy = normal_energy = 0;
                }
            }
        }

        // Subtract the predicted echo at the normal one-hop delay.
        // Train afterwards on pre-emphasized samples. Retire the temporary
        // path on convergence or a bad prediction, and always by 1.5 s.
        bool send(const history& render, const frame& mic, std::array<float, H>& out) noexcept {
            if (!remaining)
                return false;
            // At 256 samples the first send still contains the prefix
            // of the old room. Neither predict over it nor train on it.
            const auto begin = span == 2 * H && remaining == duration ? skip : 0;
            if (begin == H) {
                remaining -= H;
                return false;
            }
            const auto* x = render.data() + History + 1 - delay - (taps - 1);
            residual    err{};
            for (std::size_t i = begin; i < err.size(); ++i)
                err[i] = mic[i] - dot(x + i, impulse.data(), taps);
            const float memory = H == 128 ? .8f : .64f;
            const auto  input  = dot(mic.data() + begin, mic.data() + begin, H - begin);
            const auto  error  = dot(err.data() + begin, err.data() + begin, H - begin);
            mic_energy         = memory * mic_energy + input;
            residual_energy    = memory * residual_energy + error;
            normal_energy      = memory * normal_energy + dot(out.data() + begin, out.data() + begin, H - begin);
            if (!(residual_energy < mic_energy) || !(error <= 4.f * input)) {
                remaining = 0;
                return false;
            }
            const bool stop = remaining <= H || residual_energy < .05f * mic_energy;
            train(x, mic, begin);
            // After 32 ms mix in a quieter normal send. At H=128 the
            // normal send has already covered the first 16 ms, so give
            // it half as much weight. After 100 ms favor it unless it
            // is nearly muted or louder than the temporary path.
            float weight = 1.f;
            if (remaining <= duration - attack) {
                const float ratio = normal_energy / (residual_energy + 1.e-9f);
                weight            = std::clamp(std::max(1.f - 4.f * ratio, ratio - .5f), 0.f, 1.f);
            }
            else if (remaining <= duration - span && normal_energy < residual_energy)
                weight = H == 128 ? .9375f : .875f;
            blend(mic, err, out, begin, weight, stop);
            return true;
        }
    };

} // namespace echo_eval

#endif // CAT_AF_TOOLS_ECHO_EVAL_OVERLAP_RECOVERY_H
