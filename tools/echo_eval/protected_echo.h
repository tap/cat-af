// Copyright 2026 Timothy Place
// Experimental 16 kHz mono echo processor. Input and output are normalized floats.
#ifndef CAT_AF_TOOLS_PROTECTED_ECHO_H
#define CAT_AF_TOOLS_PROTECTED_ECHO_H

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

#include "cat_af/canceller.h"
#include "cat_af/residual_suppressor.h"

namespace echo_eval {

    enum class protection { detect, project, combined };

    struct events {
        std::uint32_t invalid_input{}, model_faults{}, send_faults{}, dry_hops{}, projections{};
        std::uint32_t tap_projections{}, nonfinite{};
        float         main_peak{}, shadow_peak{}, send_peak{}, raw_send_peak{};
    };

    // A fault discards the entire hop. Never feed a rejected prediction into the
    // suppressor. A delayed dry hop covers the suppressor's priming interval too.
    template <std::size_t H>
    class processor {
        static_assert(H == 128 || H == 256);
        using C     = cat_af::canceller<float, 1, 1, H, H == 128 ? 16 : 4, cat_af::kalman, cat_af::no_prewhitening,
                                        cat_af::no_guard, 2, cat_af::kalman_policy::normalized>;
        using S     = cat_af::residual_suppressor<float, 1, 1, H, 8>;
        using block = std::array<float, H>;
        const C                  filter     = *C::from_spec(C::spec_type::echo(16000));
        const S                  suppressor = *S::from_spec(S::spec_type::echo(16000, H));
        typename C::state        cs{};
        typename C::workspace    cw{};
        typename S::state        ss{};
        typename S::workspace    sw{};
        std::array<float, 3 * H> stages{};
        block                    dry{};
        bool                     prime{}, seen_render{};
        const protection         policy;
        events                   stats{};

        static bool valid(float x) noexcept {
            return x >= -1 && x <= 1;
        }

        void restart() noexcept {
            filter.reset(cs);
            suppressor.reset(ss);
            seen_render = false;
            prime       = true;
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

        bool predict(const std::array<float, H * 2>& in) noexcept {
            const auto before = cs.guard.projections;
            if (filter.run(cs, cw, in, stages) != H)
                return false;
            stats.tap_projections += cs.guard.projections - before;
            if (cs.counters[0].non_finite || !powers(cs.variance) || !powers(cs.shadow.variance) || !powers(cs.noise)
                || !powers(cs.shadow_noise))
                return false;
            bool good = true;
            for (std::size_t i = 0; i < H; ++i) {
                const float a = stages[3 * i + 2], b = cw.estimate[i];
                stats.main_peak   = std::max(stats.main_peak, std::abs(a));
                stats.shadow_peak = std::max(stats.shadow_peak, std::abs(b));
                if (!std::isfinite(a) || !std::isfinite(b))
                    ++stats.nonfinite;
                seen_render = seen_render || std::abs(in[2 * i]) > 1e-7f;
                good        = good && valid(a) && valid(b) && valid(stages[3 * i + 1]) && valid(cw.residual[i]);
            }
            if (!good && policy != protection::project)
                return false;
            return policy == protection::detect || (constrain(cs.filter) && constrain(cs.shadow.filter));
        }

        bool send(block& out, bool rendered) noexcept {
            if (suppressor.run(ss, sw, stages, out) != H || ss.counters[0].non_finite || !powers(ss.floor_power))
                return false;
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
            return ok;
        }

      public:
        explicit processor(protection how = protection::detect) noexcept
        : policy(how) {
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
            return C::reading(cs);
        }

        void process(const std::array<float, H * 2>& in, block& out) noexcept {
            bool       fault    = true;
            const bool rendered = seen_render;
            if (!std::all_of(in.begin(), in.end(), valid))
                ++stats.invalid_input;
            else if (!predict(in))
                ++stats.model_faults;
            else if (!send(out, rendered))
                ++stats.send_faults;
            else
                fault = false;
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
#endif
