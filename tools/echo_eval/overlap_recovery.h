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
        static constexpr std::size_t lookahead = 128, segment = 16, memory_samples = 1024;
        using residual = std::array<float, H + lookahead>;
        using samples  = std::array<float, span>;
        using filter   = std::array<float, taps>;
        using rows     = std::array<double, span / stride>;
        using frame    = std::array<float, 2 * H>;
        using lags     = std::array<float, History + 1>;
        using history  = std::array<float, History + 2 * H + 1>;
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

        bool  tail_change{}, falling{}, dipped{};
        float coupling_mic{}, coupling_render{};

        // A second, more diffuse model tests the *new* room. Give the
        // direct reflection a narrow peak, plus a tail with a power
        // time constant of 450 samples. The two exponentials in the
        // tail integrate to approximately 450 + 37.5 samples.
        static constexpr std::size_t diffuse = 1536;
        using spread                         = std::array<float, diffuse>;
        static spread late_weights() noexcept {
            spread w{};
            for (std::size_t j = 0; j < diffuse; ++j) {
                const float d = float(diffuse - 1 - lead) - float(j);
                w[j]          = std::exp(d < 0 ? d / 37.5f : -d / 450.f) / 488.f + .05f * std::exp(-std::abs(d) / 2.f);
            }
            return w;
        }
        inline static const auto late = late_weights();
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

        template <class T, class U>
        static auto dot(const T* x, const U* y, std::size_t n) noexcept {
            decltype(T{} * U{}) sum = 0;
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
        // Use double for the solve. With narrowband input, rounding
        // each iteration to float can flip the decision at unity gain.
        // Only the final, heavily loaded fit needs to produce taps.
        struct fit_result {
            float score;
            float power;
        };

        template <std::size_t N>
        fit_result fit(const float* x, double loading, const std::array<float, N>& weights, std::size_t offset = 0,
                       std::array<float, N>* response = nullptr, fit_result sufficient = {}) const noexcept {
            const auto n = (span - skip) / stride;
            x += skip;
            const auto  width = N - offset;
            const auto* w     = weights.data() + offset;
            rows        r{}, direction{}, projected{};
            double      trace = 0;
            for (std::size_t i = 0; i < n; ++i) {
                r[i] = direction[i] = onset[skip + i * stride];
                const auto* b       = x + i * stride;
                for (std::size_t j = 0; j < width; ++j)
                    trace += double(b[j]) * b[j] * w[j];
            }
            const double mean   = trace / double(n);
            const double energy = dot(r.data(), r.data(), n);
            if (response)
                response->fill(0);
            if (mean < 1.e-6f || energy < float(n) * 1.e-6f)
                return {};
            double cost = 0, rr = energy;
            for (int k = 0; k < 16 && rr > 1.e-8f * energy; ++k) {
                std::array<double, N> delta{};
                for (std::size_t i = 0; i < n; ++i) {
                    const auto* b = x + i * stride;
                    for (std::size_t j = 0; j < width; ++j)
                        delta[j] += b[j] * direction[i];
                }
                for (std::size_t j = 0; j < width; ++j)
                    delta[j] *= w[j];
                // Evaluate four rows in parallel without reassociating
                // the products in any one dot product.
                std::size_t row = 0;
                for (; row + 4 <= n; row += 4) {
                    double      sum[4]{};
                    const auto* b = x + row * stride;
                    for (std::size_t j = 0; j < width; ++j)
                        for (std::size_t i = 0; i < 4; ++i)
                            sum[i] += b[j + i * stride] * delta[j];
                    for (std::size_t i = 0; i < 4; ++i)
                        projected[row + i] = sum[i] + loading * mean * direction[row + i];
                }
                for (std::size_t i = row; i < n; ++i)
                    projected[i] = dot(x + i * stride, delta.data(), width) + loading * mean * direction[i];
                const double denom = dot(direction.data(), projected.data(), n);
                if (!(denom > 0))
                    return {};
                const double step = rr / denom;
                cost += step * rr;
                // Every accepted CG step adds nonnegative cost. Stop
                // only when the rounded value already exceeds the
                // last bound that could affect this decision. Always
                // finish a fit used to rank lags or produce taps.
                if constexpr (N == diffuse) {
                    if (!response && sufficient.power > 0 && float(cost / double(n)) > sufficient.power)
                        break;
                }
                else if (!response && sufficient.score > 0 && float(cost * mean / energy) > sufficient.score)
                    break;
                if (response) {
                    for (std::size_t j = 0; j < width; ++j)
                        (*response)[j] += float(step * delta[j]);
                }
                for (std::size_t i = 0; i < n; ++i)
                    r[i] -= step * projected[i];
                const double next = dot(r.data(), r.data(), n);
                for (std::size_t i = 0; i < n; ++i)
                    direction[i] = r[i] + next / rr * direction[i];
                rr = next;
            }
            const double score = cost * mean / energy;
            if (!std::isfinite(score))
                return {};
            return {float(score), float(cost / double(n))};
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

        struct reflections {
            std::array<std::size_t, 3> delay{};
            std::array<float, 3>       strength{};
            float                      coherence{};
        };

        static auto distance(std::size_t a, std::size_t b) noexcept {
            return std::max(a, b) - std::min(a, b);
        }

        // Correlate adjacent offsets together. Each lane still visits
        // samples in order, even when the compiler uses vector loads.
        void scan(const float* x, std::size_t count, const samples& high, lags& scores,
                  std::size_t furthest) const noexcept {
            constexpr std::size_t lanes = 8;
            std::size_t           j     = 0;
            for (; j + lanes <= count; j += lanes) {
                float cross[lanes]{}, energy[lanes]{};
                for (auto i = skip; i < span; ++i) {
                    for (std::size_t k = 0; k < lanes; ++k) {
                        const float v = x[j + i + k];
                        cross[k] += v * high[i];
                        energy[k] += v * v;
                    }
                }
                for (std::size_t k = 0; k < lanes; ++k)
                    scores[furthest - j - k] = cross[k] * cross[k] / (energy[k] + .0001f);
            }
            for (; j < count; ++j) {
                const auto* p        = x + j + skip;
                const auto  c        = dot(p, high.data() + skip, span - skip);
                scores[furthest - j] = c * c / (dot(p, p, span - skip) + .0001f);
            }
        }

        // Search only the first 32 ms of new signal. Pass just three
        // peaks to the solver so its workspace can reuse this stack.
        bool locate(const history& whitened, std::size_t last, reflections& peaks) const noexcept {
            samples high{};
            for (std::size_t i = skip + 1; i < span; ++i)
                high[i] = onset[i] - .95f * onset[i - 1];
            const float power = dot(high.data(), high.data(), span);
            // Only the furthest windows need samples shifted out while
            // collecting the onset. Stitch that boundary separately.
            lags       scores{};
            const auto count = span - 2 * H + back;
            if (count) {
                std::array<float, 2 * span - H> edge;
                std::copy_n(prefix.data(), count, edge.data());
                std::copy_n(whitened.data() + 1, span - 1, edge.data() + count);
                scan(edge.data(), count, high, scores, History);
            }
            const auto* x = whitened.data() + 1;
            scan(x, History + 1 - count, high, scores, History - count);
            const auto  best      = std::max_element(scores.begin(), scores.end());
            const auto  lag       = std::size_t(best - scores.begin());
            const float strongest = *best;
            if (lag < lead || lag > last || !(power > 0) || strongest < .12f * power || distance(lag, old_delay) < 32)
                return false;
            peaks.coherence = std::max(strongest / power, 1.f / 3.f);
            for (std::size_t i = 0; i < peaks.delay.size(); ++i) {
                const auto peak   = std::max_element(scores.begin(), scores.begin() + last + 1);
                const auto d      = std::size_t(peak - scores.begin());
                peaks.delay[i]    = d;
                peaks.strength[i] = *peak;
                if (i == 2 && *peak > .5f * strongest) {
                    // An admissible lag always has a full window in x.
                    const auto* winner = x + (History - count - lag) + skip;
                    if (*peak > .9f * strongest || periodic(winner, span - skip))
                        return false;
                }
                std::fill(scores.begin() + (d > 32 ? d - 32 : 0), scores.begin() + std::min(d + 33, scores.size()),
                          0.f);
            }
            return true;
        }

        bool acquire(const history& render, const history& whitened) noexcept {
            const auto  start = render.size() - span - back;
            reflections peaks{};
            if (!locate(whitened, start - taps + lead, peaks))
                return false;
            const auto lag = peaks.delay[0];

            // Late energy can make even an echo-only fit expensive.
            // A dominant reflection reduces this uncertainty. Bound the
            // correction for weak peaks: a second voice also weakens them.
            const float tail      = tail_fraction();
            const float coherence = peaks.coherence;
            // Reaching into the previous hop adds uncertainty about
            // which samples were recorded in the old room.
            const float floor = 3.f * (1.f + float(back) / span);
            const float limit = std::clamp(tail / (.04f * coherence), floor, 10.f);
            // A long tail in the preceding room can overstate how
            // expensive a fit to the new room should be. Keep the
            // minimum cost at every lag. If only the old tail would
            // veto recovery, demand more from the new-room test.
            // Reconsider only when the measured tail at least doubles
            // the cost requirement. Missing history is not evidence.
            const bool long_tail = old_delay + 2 * taps <= History && limit >= 2.f * floor;
            tail_change          = false;
            float best_cost      = 0;
            auto  chosen         = lag;
            float dominant_cost  = 0;
            for (std::size_t i = 0; i < peaks.delay.size(); ++i) {
                const auto  d = peaks.delay[i];
                const auto* x = render.data() + start - (std::max(d, lead) - lead) - (taps - 1);
                const bool  contender =
                    i == 0 || (d >= lead && d < chosen - lead && peaks.strength[i] >= .7f * peaks.strength[0]);
                const float cost = fit<taps>(x, .0036, prior, 0, nullptr, {contender ? 0.f : limit, 0.f}).score;
                if (!(cost > (long_tail ? floor : limit)))
                    return false;
                tail_change = tail_change || cost <= limit;
                if (i == 0)
                    dominant_cost = cost;
                // A stronger, later reflection can place the direct
                // sound before the first tap. Prefer a credible earlier
                // arrival when it explains the onset at lower cost.
                if (i == 0 || (contender && cost < best_cost)) {
                    chosen    = d;
                    best_cost = cost;
                }
            }
            // With conflicting room evidence, keep the dominant
            // peak unless moving earlier materially improves the fit.
            if (tail_change && best_cost > .9f * dominant_cost)
                chosen = lag;
            if (distance(chosen, old_delay) < 32)
                return false;
            delay = chosen - lead;
            // A short room can become a long one. Check the gain
            // required to explain the onset as reverberation, using
            // up to 96 ms of available history. Shrink the previous
            // amplitude gain toward a nominal 6 dB return loss in log
            // space, giving the old path a quarter of the weight.
            // The new path can have a different gain.
            const auto      stop     = start - delay + 1;
            const auto      width    = std::min(stop, diffuse);
            const float     coupling = std::sqrt(coupling_mic / (coupling_render + 1.e-9f));
            constexpr float nominal  = .5f;
            const float     expected = nominal * nominal * std::sqrt(coupling / nominal);
            const float     required = (tail_change ? .90f : .78f) * expected;
            const auto      model =
                fit<diffuse>(render.data() + stop - width, .0036, late, diffuse - width, nullptr, {0.f, required});
            if (!(model.power > required))
                return false;
            // Use the existing one-hop lookahead and heavier loading for
            // the initial prediction to avoid fitting the local voice.
            const auto* x = render.data() + start - delay - (taps - 1);
            // Regularize more when the old tail is unreliable. Limit
            // the influence of the local onset on the initial impulse.
            return fit(x, tail_change ? 1. : .65, prior, 0, &impulse).score > 0;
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
                // A single excursion can mark the old room as new.
                // Require sustained disruption in the recovered suffix.
                const auto* past = error.data() + H - back;
                if (dot(past, past, back) < floor * float(back))
                    back = 0;
                if (back) {
                    skip = 0;
                    std::copy_n(mic.data() + H - back, back, onset.data());
                }
            }
            skip     = (skip + stride - 1) / stride * stride;
            captured = back;
            std::copy_n(whitened.data() + H + 1 - back, span - 2 * H + back, prefix.data());
            prediction_power = innovation_power = correlation = 0;
        }

        void train(const float* x, const frame& mic, std::size_t begin) noexcept {
            // A disputed room fit can absorb a local onset. Give it
            // less weight in each update until fast adaptation ends.
            const float fast_rate = tail_change ? .15f : .20f;
            const float rate      = remaining > duration - attack ? fast_rate : .015f;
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

        // A hard speech gate leaves a step even when the residual
        // echo is still loud. A seventh difference rejects smooth
        // changes. Compare the strongest edge to the high-frequency
        // background after it, leaving the step response out of that
        // estimate. Defer edges peaking in the following segment.
        static std::size_t abrupt_end(const float* x) noexcept {
            float       peak = 0, background = 0;
            std::size_t index = 0;
            for (std::size_t i = 0; i + 7 < lookahead; ++i) {
                const auto* p = x + i;
                const float v = (p[0] - p[7]) - 7.f * (p[1] - p[6]) + 21.f * (p[2] - p[5]) - 35.f * (p[3] - p[4]);
                if (i < segment + 4 && v * v > peak) {
                    peak  = v * v;
                    index = i;
                }
                else if (i >= segment + 8)
                    background += v * v;
            }
            // Approximately seven times the RMS of the 97 later samples.
            return peak > .5f * background && index < segment ? index + 4 : 0;
        }

        // A loud prefix can conceal a disconnected microphone. Test
        // forward from each sample and bound the ordinary overlap-add
        // tail as well. Leave any returning audio to the normal send.
        static std::size_t safe_prefix(const frame& mic, const residual& err, std::array<float, H>& out,
                                       std::size_t begin) noexcept {
            constexpr float floor = segment * .5e-6f;
            auto            safe  = H;
            for (auto j = begin; j < H; ++j) {
                if (mic[j] * mic[j] >= floor)
                    continue;
                const float live = dot(mic.data() + j, mic.data() + j, segment);
                if (live >= floor)
                    continue;
                if (safe == H && dot(err.data() + j, err.data() + j, segment) > 4.f * live)
                    safe = j;
                if (safe < H)
                    out[j] = std::clamp(out[j], -std::abs(mic[j]), std::abs(mic[j]));
            }
            return safe;
        }

        // Check the next 8 ms using the existing one-hop delay. Compare
        // with a slower estimate of speech power (64 ms), including an
        // allowance for residual echo that follows the mic level. After
        // a drop, require stronger evidence to reopen than to stay open.
        void blend(const frame& mic, const residual& err, std::array<float, H>& out, std::size_t begin, float weight,
                   bool stop, std::size_t safe) noexcept {
            // A pause in weak speech can look like convergence. During
            // fast adaptation hand back only to a quieter ordinary send.
            // The independent disconnect guard still takes priority.
            const bool can_release = remaining <= duration - attack || normal_energy < residual_energy;
            for (std::size_t i = 0; i < safe; i += segment) {
                if (i + segment <= begin)
                    continue;
                const auto  first  = std::max(i, begin);
                const auto  end    = i + segment;
                const float energy = dot(err.data() + first, err.data() + first, end - first);
                recent += (energy - float(end - first) * recent) / float(memory_samples);
                std::size_t cut    = 0;
                float       target = stop ? 0.f : weight;
                if (!stop && can_release && remaining <= duration - 256) {
                    const float ahead       = dot(err.data() + end, err.data() + end, lookahead);
                    const float input_power = dot(mic.data() + end, mic.data() + end, lookahead);
                    const float ratio       = ahead / (lookahead * recent + .075f * input_power + 1.e-9f);

                    if (ahead < .5f * input_power && ratio < 1.5f)
                        cut = abrupt_end(mic.data() + i);
                    if (cut) {
                        stop   = true;
                        target = 0;
                    }
                    else if (ratio < (quiet ? .45f : .25f)) {
                        quiet += segment;
                        target = 0;
                        if (quiet >= 256)
                            stop = true;
                    }
                    else
                        quiet = 0;

                    // The first prediction starts two hops before the
                    // end of collection. Allow one time constant after
                    // collection to observe a weak voice. Until the
                    // power estimate settles, a gradual ending may
                    // still miss the quiet threshold.
                    const auto elapsed = duration - remaining + end;
                    const bool settling =
                        elapsed + lookahead >= 2 * H + memory_samples && elapsed <= 2 * memory_samples;
                    // A low residual alone may be ongoing speech.
                    // Require evidence of over-subtraction in two
                    // successive windows. For prediction p = mic - err,
                    // err.p must be below -1/4 of the residual energy.
                    const bool low =
                        settling && ratio < .5f && dot(err.data() + end, mic.data() + end, lookahead) < .75f * ahead;
                    // Only the mix changes. Keep training and leave
                    // the retirement timer to the quiet detector.
                    dipped  = normal_energy < .01f * residual_energy && (dipped ? ratio < .7f : falling && low);
                    falling = low;
                    if (dipped)
                        target = 0;
                }
                else
                    falling = dipped = false;
                for (std::size_t j = first; j < std::min(end, safe); ++j) {
                    const float fade = float(j - first + 1) / float(end - first);
                    // Finish a short fade before a hard cutoff.
                    const float g = cut ? mix * std::clamp((float(i + cut - 1) - float(j)) / 4.f, 0.f, 1.f)
                                        : mix + fade * (target - mix);
                    out[j] += g * (err[j] - out[j]);
                }
                mix = target;
            }
            remaining = (stop || safe < H) ? 0 : remaining - H;
        }

      public:
        void reset() noexcept {
            room.fill(0);
            tail_change  = false;
            coupling_mic = coupling_render = 0;
            armed                          = 0;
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
            // Track pre-emphasized echo coupling only on trusted
            // fits, using the same time constant at both hop sizes.
            if (fitted && anchor <= History) {
                constexpr float fade = H == 128 ? .9f : .81f;
                float           g    = 0;
                for (std::size_t j = H; j < 2 * H; ++j) {
                    const auto m = mic[j] - .95f * mic[j - 1];
                    g += m * m;
                }
                const auto* x   = whitened.data() + History + 1 + H - anchor;
                coupling_mic    = fade * coupling_mic + g;
                coupling_render = fade * coupling_render + dot(x, x, H);
            }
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
                    falling = dipped = false;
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
            const auto  safe   = safe_prefix(mic, err, out, begin);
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
            // In a long-to-short transition the ordinary send can
            // still be muting the onset. Defer this blend until attack
            // ends, retaining the independent quiet and power checks.
            else if (!tail_change && remaining <= duration - span && normal_energy < residual_energy)
                weight = H == 128 ? .9375f : .875f;
            blend(mic, err, out, begin, weight, stop, safe);
            return true;
        }
    };

} // namespace echo_eval

#endif // CAT_AF_TOOLS_ECHO_EVAL_OVERLAP_RECOVERY_H
