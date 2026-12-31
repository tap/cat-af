/// @file canceller.cpp
/// @brief The canceller's per-bin loops and sums (detail/canceller_kernel.h), in float and in
/// double.
//
// Copyright 2026 Timothy Place
//
// MuTap's diagonal frequency-domain Kalman filter (`include/mutap/fd_kalman.h`), its NLMS core
// with its IPC and gates (`include/mutap/fdaf.h`) and its chain's receive tracker and comparators
// (`include/mutap/postfilter.h`), at c6ce7a7 (NOTICE.md), each expression as MuTap writes it, so
// that the canceller's bits are MuTap's own. Compiled at contraction off, as the core is.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <type_traits>

#include "cat_af/detail/canceller_kernel.h"

// On MVE the complex products must stay scalar under GCC. GCC 13 vectorizes a complex product for the Cortex-M55
// into MVE's VCMUL and VCMLA, whose accumulation is fused though the core is built with
// contraction off (the FFT FIR's float output differed on that key alone, Bench run
// 46021806011). Clang does not vectorize them so on the targets CI builds.
#if defined(__GNUC__) && !defined(__clang__)
#define CAT_AF_CANCELLER_SCALAR __attribute__((optimize("no-tree-vectorize")))
#else
#define CAT_AF_CANCELLER_SCALAR
#endif

#include "cat_af/namespace.h"

CAT_AF_BEGIN_NAMESPACE


namespace detail {

    template <typename T>
    CAT_AF_CANCELLER_SCALAR T canceller_energy(const T* x, std::size_t n) noexcept {
        T s = T(0);
        for (std::size_t i = 0; i < n; ++i) {
            s += x[i] * x[i];
        }
        return s;
    }

    template <typename T>
    CAT_AF_CANCELLER_SCALAR T canceller_energy_strided(const T* x, std::size_t n, std::size_t stride) noexcept {
        T s = T(0);
        for (std::size_t i = 0; i < n; ++i) {
            s += x[i * stride] * x[i * stride];
        }
        return s;
    }

    template <typename T>
    CAT_AF_CANCELLER_SCALAR T canceller_sum(const T* x, std::size_t n) noexcept {
        T s = T(0);
        for (std::size_t i = 0; i < n; ++i) {
            s += x[i];
        }
        return s;
    }

    template <typename T>
    void canceller_reset_variance(T* variance, std::size_t refs, std::size_t partitions, std::size_t bins, T initial,
                                  T decay) noexcept {
        for (std::size_t r = 0; r < refs; ++r) {
            T p0 = initial;
            for (std::size_t p = 0; p < partitions; ++p) {
                T* const row = variance + (r * partitions + p) * bins;
                for (std::size_t k = 0; k < bins; ++k) {
                    row[k] = p0;
                }
                p0 *= decay;
            }
        }
    }

    template <typename T>
    void canceller_reinflate(T* variance, std::size_t refs, std::size_t partitions, std::size_t bins, T initial,
                             T decay) noexcept {
        for (std::size_t r = 0; r < refs; ++r) {
            T p0 = initial;
            for (std::size_t p = 0; p < partitions; ++p) {
                T* const row = variance + (r * partitions + p) * bins;
                for (std::size_t k = 0; k < bins; ++k) {
                    row[k] = row[k] < p0 ? p0 : row[k];
                }
                p0 *= decay;
            }
        }
    }

    template <typename T>
    CAT_AF_CANCELLER_SCALAR void canceller_novelty(const catenae::complex<T>* newest,
                                                   const catenae::complex<T>* previous, catenae::complex<T>* numerator,
                                                   T* denominator, T* discount, std::size_t half,
                                                   const canceller_numbers<T>& n) noexcept {
        const T    bc     = n.novelty_smoothing;
        const T    ob     = T(1) - bc;
        const auto update = [&](std::size_t bin, T nr, T ni, T mag) noexcept {
            numerator[bin].re = bc * numerator[bin].re + ob * nr;
            numerator[bin].im = bc * numerator[bin].im + ob * ni;
            denominator[bin]  = bc * denominator[bin] + ob * mag;
            const T num       = numerator[bin].re * numerator[bin].re + numerator[bin].im * numerator[bin].im;
            const T den       = denominator[bin] * denominator[bin] + n.regularization;
            T       nu        = T(1) - num / den;
            nu                = nu < n.novelty_floor ? n.novelty_floor : nu;
            discount[bin]     = nu > T(1) ? T(1) : nu;
        };
        const T d0 = newest[0].re * previous[0].re;
        update(0, d0, T(0), d0 < T(0) ? -d0 : d0);
        const T dn = newest[half].re * previous[half].re;
        update(half, dn, T(0), dn < T(0) ? -dn : dn);
        for (std::size_t k = 1; k < half; ++k) {
            const T ar = newest[k].re;
            const T ai = newest[k].im;
            const T br = previous[k].re;
            const T bi = previous[k].im;
            update(k, ar * br + ai * bi, ai * br - ar * bi, std::sqrt((ar * ar + ai * ai) * (br * br + bi * bi)));
        }
    }

    template <typename T>
    CAT_AF_CANCELLER_SCALAR bool canceller_concentrated(const catenae::complex<T>* u, std::size_t stride,
                                                        std::size_t refs, std::size_t half, T guard,
                                                        T regularization) noexcept {
        T          top[4] = {T(0), T(0), T(0), T(0)};
        T          total  = T(0);
        const auto feed   = [&](T p2) noexcept {
            total += p2;
            if (p2 > top[3]) {
                top[3] = p2;
                for (int j = 3; j > 0 && top[j] > top[j - 1]; --j) {
                    const T t  = top[j - 1];
                    top[j - 1] = top[j];
                    top[j]     = t;
                }
            }
        };
        // Reference 0's power, then each other's added: at one reference MuTap's expression.
        const auto edge = [&](std::size_t k) noexcept {
            T p2 = u[k].re * u[k].re;
            for (std::size_t r = 1; r < refs; ++r) {
                const catenae::complex<T>& v = u[r * stride + k];
                p2 += v.re * v.re;
            }
            return p2;
        };
        feed(edge(0));
        feed(edge(half));
        for (std::size_t k = 1; k < half; ++k) {
            T p2 = u[k].re * u[k].re + u[k].im * u[k].im;
            for (std::size_t r = 1; r < refs; ++r) {
                const catenae::complex<T>& v = u[r * stride + k];
                p2 += v.re * v.re + v.im * v.im;
            }
            feed(p2);
        }
        const T concentration = (top[0] + top[1] + top[2] + top[3]) / (total + regularization);
        return total > regularization && concentration > guard;
    }

    template <typename T>
    CAT_AF_CANCELLER_SCALAR void canceller_mac(catenae::complex<T>* y, const catenae::complex<T>* a,
                                               const catenae::complex<T>* b, std::size_t half) noexcept {
        y[0].re += a[0].re * b[0].re;
        y[half].re += a[half].re * b[half].re;
        for (std::size_t k = 1; k < half; ++k) {
            const T ar = a[k].re;
            const T ai = a[k].im;
            const T br = b[k].re;
            const T bi = b[k].im;
            y[k].re += ar * br - ai * bi;
            y[k].im += ar * bi + ai * br;
        }
    }

    namespace {

        /// The near-end power, or the error's own past the transient floor, plus the
        /// regularization (MuTap's `inst_floor`).
        template <typename T>
        T innovation_floor(T psi, T inst, const canceller_numbers<T>& n) noexcept {
            const T psi_eff = (inst > n.transient_floor * psi && n.transient_floor > T(0)) ? inst : psi;
            return psi_eff + n.regularization;
        }

        template <typename T>
        T squared(T re, T im) noexcept {
            return re * re + im * im;
        }

#if defined(__SOFTFP__)
        // Return the biased binary32 exponent, ignoring the sign bit.
        int binary_exponent(float value) noexcept {
            std::uint32_t bits;
            std::memcpy(&bits, &value, sizeof(bits));
            return static_cast<int>((bits >> 23) & 255u);
        }

        // On targets with software floating point, first certify the common case by
        // exponent bounds. With e the larger component exponent, |E|^2/16 < 2^(2e-1).
        // Since |b|^2 <= P D, both floors are inactive if D dominates P times
        // max(1/6400, |E|^2/16). Keep one bit of headroom for rounding.
        template <typename T>
        bool needs_limit(T d, T p, T er, T ei) noexcept {
            if constexpr (std::is_same<T, float>::value) {
                const int e = std::max(binary_exponent(er), binary_exponent(ei)) - 127;
                return binary_exponent(d) - binary_exponent(p) <= std::max(-11, 2 * e);
            }
            return true;
        }
#endif

        // Let b be the gain numerator, P the predicted variance and D the innovation
        // power. Since |b|^2 <= P D, using at least P/6400 bounds the gain by 80.
        // Also use at least |b E|^2/(16 D) to bound the correction by four. A large
        // proposed change then shrinks smoothly and the filter can still learn.
        template <typename T>
        T correction_power(T d, T p, T numerator, T error) noexcept {
            constexpr T k_inverse = T(1) / T(6400);
            const T     floor     = std::max(d, p * k_inverse);
            const T     step      = numerator * (error * T(0.0625));
#if defined(__SOFTFP__)
            return step > floor * d ? step / d : floor;
#else
            return std::max(floor, step / d);
#endif
        }

    } // namespace

    template <typename T>
    CAT_AF_CANCELLER_SCALAR void canceller_floor(T* denominator, const T* noise, const catenae::complex<T>* error,
                                                 std::size_t half, const canceller_numbers<T>& n) noexcept {
        denominator[0]    = innovation_floor(noise[0], error[0].re * error[0].re, n);
        denominator[half] = innovation_floor(noise[half], error[half].re * error[half].re, n);
        for (std::size_t k = 1; k < half; ++k) {
            const T er     = error[k].re;
            const T ei     = error[k].im;
            denominator[k] = innovation_floor(noise[k], er * er + ei * ei, n);
        }
    }

    template <typename T>
    CAT_AF_CANCELLER_SCALAR void canceller_predict(T* variance, T* denominator, const catenae::complex<T>* u,
                                                   const catenae::complex<T>* w, std::size_t half, T a2, T q) noexcept {
        variance[0]    = a2 * variance[0] + q * w[0].re * w[0].re;
        variance[half] = a2 * variance[half] + q * w[half].re * w[half].re;
        denominator[0] += u[0].re * u[0].re * variance[0];
        denominator[half] += u[half].re * u[half].re * variance[half];
        for (std::size_t k = 1; k < half; ++k) {
            const T hr  = w[k].re;
            const T hi  = w[k].im;
            variance[k] = a2 * variance[k] + q * (hr * hr + hi * hi);
            const T ur  = u[k].re;
            const T ui  = u[k].im;
            denominator[k] += (ur * ur + ui * ui) * variance[k];
        }
    }

    // On MVE an auto-vectorized complex multiply can contract despite -ffp-contract=off.
#if defined(__ARM_FEATURE_MVE)
#define CAT_AF_DIAGONAL CAT_AF_CANCELLER_SCALAR
#else
#define CAT_AF_DIAGONAL
#endif
    template <typename T>
    CAT_AF_DIAGONAL void canceller_correct(catenae::complex<T>* w, T* variance, const T* denominator,
                                           const catenae::complex<T>* u, const catenae::complex<T>* error,
                                           const T* discount, std::size_t half, bool limit) noexcept {
#if defined(__SOFTFP__)
        for (std::size_t k = 0; k <= half; ++k) {
#else
        for (const std::size_t k : {std::size_t{0}, half}) {
            const T p  = variance[k];
            const T u0 = u[k].re;
            const T e  = error[k].re;
            const T d  = denominator[k];
            const T g  = p / (limit ? correction_power(d, p, (p * u0) * (p * u0), e * e) : d);
            const T nu = discount != nullptr ? discount[k] : T(1);
            w[k].re += g * u0 * e;
            variance[k] *= T(1) - T(0.5) * g * u0 * u0 * nu;
        }
        for (std::size_t k = 1; k < half; ++k) {
#endif
            const T ur    = u[k].re;
            const T ui    = u[k].im;
            const T er    = error[k].re;
            const T ei    = error[k].im;
            const T p     = variance[k];
            const T d     = denominator[k];
            bool    check = limit;
#if defined(__SOFTFP__)
            check = check && needs_limit(d, p, er, ei);
#endif
            const T g  = p / (check ? correction_power(d, p, squared(p * ur, p * ui), squared(er, ei)) : d);
            const T nu = discount != nullptr ? discount[k] : T(1);
#if defined(__SOFTFP__)
            if (k == 0 || k == half) {
                w[k].re += g * ur * er;
                variance[k] *= T(1) - T(0.5) * g * ur * ur * nu;
                continue;
            }
#endif
            w[k].re += g * (ur * er + ui * ei);
            w[k].im += g * (ur * ei - ui * er);
            variance[k] *= T(1) - T(0.5) * g * (ur * ur + ui * ui) * nu;
        }
    }

#undef CAT_AF_DIAGONAL

    // The coupled Kalman core's loops are catenae's own: the submatrix-diagonal form of Zhu, Yang,
    // Li and Shang (Interspeech 2021, their eq. 21, after Malik and Enzner's letter of 2011) in
    // MuTap's convention, each reference's own terms as canceller_predict and canceller_correct
    // form them and the covariance's after them, so that a covariance of 0 leaves the library's
    // bits; and its two holds, the clamp and the floor (docs/design/joint_update.md, 3.5 and 9).

    namespace {

        /// Whether v is 0, either sign, with no `==` (-Wfloat-equal); not a number is not.
        template <typename T>
        bool is_zero(T v) noexcept {
            return v >= T(0) && v <= T(0);
        }

    } // namespace

    template <typename T>
    CAT_AF_CANCELLER_SCALAR void canceller_coupled_predict(catenae::complex<T>* covariance, T* denominator,
                                                           const catenae::complex<T>* u0, const catenae::complex<T>* u1,
                                                           std::size_t half, T a2) noexcept {
        for (const std::size_t k : {std::size_t{0}, half}) { // DC and Nyquist: real
            const T c        = a2 * covariance[k].re;
            covariance[k].re = c;
            if (!is_zero(c)) {
                denominator[k] += T(2) * (u0[k].re * c * u1[k].re);
            }
        }
        for (std::size_t k = 1; k < half; ++k) {
            const T cr    = a2 * covariance[k].re;
            const T ci    = a2 * covariance[k].im;
            covariance[k] = catenae::complex<T>{cr, ci};
            if (!is_zero(cr) || !is_zero(ci)) {
                const T u0r = u0[k].re;
                const T u0i = u0[k].im;
                const T tr  = u0r * cr - u0i * ci; // U_0 P_01
                const T ti  = u0r * ci + u0i * cr;
                denominator[k] += T(2) * (tr * u1[k].re + ti * u1[k].im); // 2 Re(U_0 P_01 conj(U_1))
            }
        }
    }

    template <typename T>
    CAT_AF_CANCELLER_SCALAR void canceller_hold_floor(T* denominator, const T* noise, const catenae::complex<T>* error,
                                                      std::size_t half, const canceller_numbers<T>& n) noexcept {
        for (const std::size_t k : {std::size_t{0}, half}) {
            const T f = innovation_floor(noise[k], error[k].re * error[k].re, n);
            if (!(denominator[k] >= f)) { // below it, or not a number
                denominator[k] = f;
            }
        }
        for (std::size_t k = 1; k < half; ++k) {
            const T er = error[k].re;
            const T ei = error[k].im;
            const T f  = innovation_floor(noise[k], er * er + ei * ei, n);
            if (!(denominator[k] >= f)) { // below it, or not a number
                denominator[k] = f;
            }
        }
    }

    namespace {

        /// The least of two discounts in a bin, or 1 where there are none.
        template <typename T>
        T least_discount(const T* discount0, const T* discount1, std::size_t k) noexcept {
            return discount0 != nullptr ? std::min(discount0[k], discount1[k]) : T(1);
        }

        /// A covariance held to the bound the variances set, |P_01|^2 <= P_00 P_11: scaled to it
        /// where it passes, or to 0 where the bound is not above 0.
        template <typename T>
        void hold_covariance(T& cr, T& ci, T v0, T v1) noexcept {
            const T m2    = cr * cr + ci * ci;
            const T bound = v0 * v1;
            if (m2 > bound) {
                const T scale = bound > T(0) ? std::sqrt(bound / m2) : T(0);
                cr *= scale;
                ci *= scale;
            }
        }

    } // namespace

    template <typename T>
    CAT_AF_CANCELLER_SCALAR void
    canceller_coupled_correct(catenae::complex<T>* w0, catenae::complex<T>* w1, T* variance0, T* variance1,
                              catenae::complex<T>* covariance, const T* denominator, const catenae::complex<T>* u0,
                              const catenae::complex<T>* u1, const catenae::complex<T>* error, const T* discount0,
                              const T* discount1, std::size_t half, bool limit) noexcept {
        // Both references use the same innovation, including at the two real endpoints.
        for (std::size_t k = 0; k <= half; ++k) {
            const T p0    = variance0[k];
            const T p1    = variance1[k];
            const T c0    = covariance[k].re;
            const T c1    = covariance[k].im;
            const T nu    = least_discount(discount0, discount1, k);
            const T u0r   = u0[k].re;
            const T u0i   = u0[k].im;
            const T u1r   = u1[k].re;
            const T u1i   = u1[k].im;
            const T er    = error[k].re;
            const T ei    = error[k].im;
            const T y0r   = c0 * u1r + c1 * u1i;
            const T y0i   = c1 * u1r - c0 * u1i;
            const T y1r   = c0 * u0r - c1 * u0i;
            const T y1i   = -(c0 * u0i) - c1 * u0r;
            const T x0r   = p0 * u0r + y0r;
            const T x0i   = -(p0 * u0i) + y0i;
            const T x1r   = p1 * u1r + y1r;
            const T x1i   = -(p1 * u1i) + y1i;
            T       d     = denominator[k];
            bool    check = limit;
#if defined(__SOFTFP__)
            check = check && needs_limit(d, std::max(p0, p1), er, ei);
#endif
            if (check) {
                // A silent uncorrelated channel contributes neither a gain nor its floor.
                T p = std::max(p0, p1);
                if (is_zero(c0) && is_zero(c1)) {
                    if (is_zero(u0r) && is_zero(u0i)) {
                        p = p1;
                    }
                    else if (is_zero(u1r) && is_zero(u1i)) {
                        p = p0;
                    }
                }
                d = correction_power(d, p, std::max(squared(x0r, x0i), squared(x1r, x1i)), squared(er, ei));
            }
            const T    g0   = p0 / d;
            const T    g1   = p1 / d;
            const bool edge = k == 0 || k == half;
            w0[k].re += edge ? g0 * u0r * er : g0 * (u0r * er + u0i * ei);
            w0[k].im += g0 * (u0r * ei - u0i * er);
            w1[k].re += edge ? g1 * u1r * er : g1 * (u1r * er + u1i * ei);
            w1[k].im += g1 * (u1r * ei - u1i * er);
            const T inv = T(1) / d;
            const T h   = T(0.5) * nu * inv;
            w0[k].re += inv * (y0r * er - y0i * ei);
            w0[k].im += inv * (y0r * ei + y0i * er);
            w1[k].re += inv * (y1r * er - y1i * ei);
            w1[k].im += inv * (y1r * ei + y1i * er);
            T v0 = p0 * (T(1) - (edge ? T(0.5) * g0 * u0r * u0r : T(0.5) * g0 * (u0r * u0r + u0i * u0i)) * nu);
            T v1 = p1 * (T(1) - (edge ? T(0.5) * g1 * u1r * u1r : T(0.5) * g1 * (u1r * u1r + u1i * u1i)) * nu);
            v0 -= h * (T(2) * p0 * (u0r * y0r - u0i * y0i) + squared(y0r, y0i));
            v1 -= h * (T(2) * p1 * (u1r * y1r - u1i * y1i) + squared(y1r, y1i));
            T cr = c0 - h * (x0r * x1r + x0i * x1i); // P_01 less (nu / 2) x_0 conj(x_1) / D
            T ci = c1 - h * (x0i * x1r - x0r * x1i);
            hold_covariance(cr, ci, v0, v1);
            variance0[k]  = v0;
            variance1[k]  = v1;
            covariance[k] = catenae::complex<T>{cr, ci};
        }
    }

    template <typename T>
    CAT_AF_CANCELLER_SCALAR void canceller_smooth_noise(T* noise, const catenae::complex<T>* error, std::size_t half,
                                                        T beta) noexcept {
        const T one_beta = T(1) - beta;
        noise[0]         = beta * noise[0] + one_beta * error[0].re * error[0].re;
        noise[half]      = beta * noise[half] + one_beta * error[half].re * error[half].re;
        for (std::size_t k = 1; k < half; ++k) {
            const T er = error[k].re;
            const T ei = error[k].im;
            noise[k]   = beta * noise[k] + one_beta * (er * er + ei * ei);
        }
    }

    // A clipped echo can have a valid prediction above full scale. Compare
    // power before limiting the two channels independently, after subtraction.
    template <typename T>
    CAT_AF_CANCELLER_SCALAR bool canceller_safe_bank(T* estimate, T* residual, std::size_t frames, std::size_t stride,
                                                     T mic) noexcept {
        const auto limit_output = [](T x) { return std::abs(x) > T(1) ? std::copysign(T(1), x) : x; };
        T          power        = T(0);
        T          error        = T(0);
        bool       over         = false;
        for (std::size_t i = 0; i < frames * stride; i += stride) {
            const T x = estimate[i], d = residual[i];
            power += x * x;
            error += d * d;
            over        = over || std::abs(x) > T(1);
            estimate[i] = limit_output(x);
            residual[i] = limit_output(d);
        }
        return power + error <= std::numeric_limits<T>::max() && (!over || power <= T(4) * mic);
    }

    template <typename T>
    bool canceller_receive(T& floor, T power, T ratio) noexcept {
        const T a = power < floor ? T(0.7) : T(0.999);
        floor += (T(1) - a) * (power - floor);
        return power > ratio * floor + T(1e-20);
    }

    template <typename T>
    void canceller_smooth_power(T& smoothed, T power, T beta) noexcept {
        smoothed += (T(1) - beta) * (power - smoothed);
    }

    template <typename T>
    bool canceller_shadow_wins(T main, T shadow, T ratio, T regularization) noexcept {
        return !(main <= ratio * shadow + regularization);
    }

    template <typename T>
    T canceller_explained(T estimate, T microphone) noexcept {
        return estimate / (microphone + T(1e-20));
    }

    template <typename T>
    T canceller_shadow_ratio(T main, T shadow) noexcept {
        constexpr T k_floor = T(1e-30); // a normal number in float too: below it, a power is 0
        if (!(main > k_floor) && !(shadow > k_floor)) {
            return T(1);
        }
        return main / (shadow + k_floor);
    }

    template <typename T>
    CAT_AF_CANCELLER_SCALAR void canceller_nlms_norm(T* norm, const catenae::complex<T>* u, std::size_t half) noexcept {
        norm[0] += u[0].re * u[0].re;
        norm[half] += u[half].re * u[half].re;
        for (std::size_t k = 1; k < half; ++k) {
            const T re = u[k].re;
            const T im = u[k].im;
            norm[k] += re * re + im * im;
        }
    }

    template <typename T>
    CAT_AF_CANCELLER_SCALAR T canceller_nlms_power(T* power, const T* norm, std::size_t half, T alpha) noexcept {
        T mean = T(0);
        for (std::size_t k = 0; k <= half; ++k) {
            power[k] = alpha * power[k] + (T(1) - alpha) * norm[k];
            mean += power[k];
        }
        mean /= static_cast<T>(half + 1);
        return mean;
    }

    template <typename T>
    CAT_AF_CANCELLER_SCALAR void canceller_nlms_auto(T* spectrum, const catenae::complex<T>* u, std::size_t half,
                                                     T a) noexcept {
        const T one_a  = T(1) - a;
        spectrum[0]    = a * spectrum[0] + one_a * u[0].re * u[0].re;
        spectrum[half] = a * spectrum[half] + one_a * u[half].re * u[half].re;
        for (std::size_t k = 1; k < half; ++k) {
            const T ur  = u[k].re;
            const T ui  = u[k].im;
            spectrum[k] = a * spectrum[k] + one_a * (ur * ur + ui * ui);
        }
    }

    template <typename T>
    CAT_AF_CANCELLER_SCALAR bool canceller_nlms_transient(T* smoothed, T& weight, const catenae::complex<T>* error,
                                                          std::size_t half, T a, T ratio) noexcept {
        const T one_a = T(1) - a;
        T       inst  = error[0].re * error[0].re + error[half].re * error[half].re;
        for (std::size_t k = 1; k < half; ++k) {
            inst += error[k].re * error[k].re + error[k].im * error[k].im;
        }
        T before = T(0);
        for (std::size_t k = 0; k <= half; ++k) {
            before += smoothed[k];
        }
        // The one-pole average starts at zero; after n hops its mass is 1 - a^n, `weight`.
        const T    mean      = (weight > T(0)) ? before / weight : T(0);
        const bool transient = ratio > T(0) && mean > T(0) && inst > ratio * mean;
        weight               = a * weight + one_a;
        canceller_smooth_noise(smoothed, error, half, a);
        return transient;
    }

    template <typename T>
    CAT_AF_CANCELLER_SCALAR void canceller_nlms_cross(catenae::complex<T>* cross, const T* spectrum,
                                                      const catenae::complex<T>* u, const catenae::complex<T>* error,
                                                      std::size_t half, T a, T& explained) noexcept {
        const T one_a  = T(1) - a;
        cross[0].re    = a * cross[0].re + one_a * u[0].re * error[0].re;
        cross[half].re = a * cross[half].re + one_a * u[half].re * error[half].re;
        if (spectrum[0] > T(0)) {
            explained += cross[0].re * cross[0].re / spectrum[0];
        }
        if (spectrum[half] > T(0)) {
            explained += cross[half].re * cross[half].re / spectrum[half];
        }
        for (std::size_t k = 1; k < half; ++k) {
            const T ur  = u[k].re;
            const T ui  = u[k].im;
            const T er  = error[k].re;
            const T ei  = error[k].im;
            cross[k].re = a * cross[k].re + one_a * (ur * er + ui * ei);
            cross[k].im = a * cross[k].im + one_a * (ur * ei - ui * er);
            if (spectrum[k] > T(0)) {
                explained += (cross[k].re * cross[k].re + cross[k].im * cross[k].im) / spectrum[k];
            }
        }
    }

    template <typename T>
    CAT_AF_CANCELLER_SCALAR T canceller_nlms_ipc(T explained, const T* smoothed, std::size_t half, T weight, T a,
                                                 std::size_t cells) noexcept {
        T total = T(0);
        for (std::size_t k = 0; k <= half; ++k) {
            total += smoothed[k];
        }
        if (!(total > T(0)) || !canceller_finite(total)) {
            return T(0);
        }
        const T coherent = explained / total;
        // Independent signals show about cells / M of apparent coherence over M hops of the
        // smoother, which holds (1 + a) / (1 - a) of them once its mass is whole.
        const T effective = ((T(1) + a) / (T(1) - a)) * weight;
        const T chance    = (effective > T(0)) ? static_cast<T>(cells) / effective : T(1);
        if (weight < T(0.5) || chance >= T(0.5)) {
            return T(0);
        }
        T ipc2 = (coherent - chance) / (T(1) - chance);
        if (!(ipc2 > T(0))) {
            ipc2 = T(0);
        }
        if (ipc2 > T(1)) {
            ipc2 = T(1);
        }
        return std::sqrt(ipc2);
    }

    template <typename T>
    CAT_AF_CANCELLER_SCALAR void canceller_nlms_factor(T* factor, const T* power, std::size_t half,
                                                       const canceller_numbers<T, nlms>& n, T ipc, T mean) noexcept {
        T step = n.step_size;
        if (n.ipc_step_scaling) {
            step *= ipc * ipc;
        }
        const T eps = n.regularization + n.relative_regularization * mean;
        for (std::size_t k = 0; k <= half; ++k) {
            factor[k] = step / (power[k] + eps);
        }
    }

    template <typename T>
    CAT_AF_CANCELLER_SCALAR void canceller_nlms_update(catenae::complex<T>* w, const T* factor,
                                                       const catenae::complex<T>* u, const catenae::complex<T>* error,
                                                       std::size_t half) noexcept {
        w[0].re += factor[0] * u[0].re * error[0].re;
        w[half].re += factor[half] * u[half].re * error[half].re;
        for (std::size_t k = 1; k < half; ++k) {
            const T ur = u[k].re;
            const T ui = u[k].im;
            const T er = error[k].re;
            const T ei = error[k].im;
            const T f  = factor[k];
            w[k].re += f * (ur * er + ui * ei);
            w[k].im += f * (ur * ei - ui * er);
        }
    }

#define CAT_AF_CANCELLER_INSTANTIATE(T)                                                                                \
    template T    canceller_energy<T>(const T*, std::size_t) noexcept;                                                 \
    template T    canceller_energy_strided<T>(const T*, std::size_t, std::size_t) noexcept;                            \
    template T    canceller_sum<T>(const T*, std::size_t) noexcept;                                                    \
    template void canceller_reset_variance<T>(T*, std::size_t, std::size_t, std::size_t, T, T) noexcept;               \
    template void canceller_reinflate<T>(T*, std::size_t, std::size_t, std::size_t, T, T) noexcept;                    \
    template void canceller_novelty<T>(const catenae::complex<T>*, const catenae::complex<T>*, catenae::complex<T>*,   \
                                       T*, T*, std::size_t, const canceller_numbers<T>&) noexcept;                     \
    template bool canceller_concentrated<T>(const catenae::complex<T>*, std::size_t, std::size_t, std::size_t, T,      \
                                            T) noexcept;                                                               \
    template void canceller_mac<T>(catenae::complex<T>*, const catenae::complex<T>*, const catenae::complex<T>*,       \
                                   std::size_t) noexcept;                                                              \
    template void canceller_floor<T>(T*, const T*, const catenae::complex<T>*, std::size_t,                            \
                                     const canceller_numbers<T>&) noexcept;                                            \
    template void canceller_predict<T>(T*, T*, const catenae::complex<T>*, const catenae::complex<T>*, std::size_t, T, \
                                       T) noexcept;                                                                    \
    template void canceller_correct<T>(catenae::complex<T>*, T*, const T*, const catenae::complex<T>*,                 \
                                       const catenae::complex<T>*, const T*, std::size_t, bool) noexcept;              \
    template void canceller_coupled_predict<T>(catenae::complex<T>*, T*, const catenae::complex<T>*,                   \
                                               const catenae::complex<T>*, std::size_t, T) noexcept;                   \
    template void canceller_hold_floor<T>(T*, const T*, const catenae::complex<T>*, std::size_t,                       \
                                          const canceller_numbers<T>&) noexcept;                                       \
    template void canceller_coupled_correct<T>(catenae::complex<T>*, catenae::complex<T>*, T*, T*,                     \
                                               catenae::complex<T>*, const T*, const catenae::complex<T>*,             \
                                               const catenae::complex<T>*, const catenae::complex<T>*, const T*,       \
                                               const T*, std::size_t, bool) noexcept;                                  \
    template void canceller_smooth_noise<T>(T*, const catenae::complex<T>*, std::size_t, T) noexcept;                  \
    template bool canceller_safe_bank<T>(T*, T*, std::size_t, std::size_t, T) noexcept;                                \
    template bool canceller_receive<T>(T&, T, T) noexcept;                                                             \
    template void canceller_smooth_power<T>(T&, T, T) noexcept;                                                        \
    template bool canceller_shadow_wins<T>(T, T, T, T) noexcept;                                                       \
    template T    canceller_explained<T>(T, T) noexcept;                                                               \
    template T    canceller_shadow_ratio<T>(T, T) noexcept;                                                            \
    template void canceller_nlms_norm<T>(T*, const catenae::complex<T>*, std::size_t) noexcept;                        \
    template T    canceller_nlms_power<T>(T*, const T*, std::size_t, T) noexcept;                                      \
    template void canceller_nlms_auto<T>(T*, const catenae::complex<T>*, std::size_t, T) noexcept;                     \
    template bool canceller_nlms_transient<T>(T*, T&, const catenae::complex<T>*, std::size_t, T, T) noexcept;         \
    template void canceller_nlms_cross<T>(catenae::complex<T>*, const T*, const catenae::complex<T>*,                  \
                                          const catenae::complex<T>*, std::size_t, T, T&) noexcept;                    \
    template T    canceller_nlms_ipc<T>(T, const T*, std::size_t, T, T, std::size_t) noexcept;                         \
    template void canceller_nlms_factor<T>(T*, const T*, std::size_t, const canceller_numbers<T, nlms>&, T,            \
                                           T) noexcept;                                                                \
    template void canceller_nlms_update<T>(catenae::complex<T>*, const T*, const catenae::complex<T>*,                 \
                                           const catenae::complex<T>*, std::size_t) noexcept;

    CAT_AF_CANCELLER_INSTANTIATE(float)
    CAT_AF_CANCELLER_INSTANTIATE(double)

#undef CAT_AF_CANCELLER_INSTANTIATE

} // namespace detail


CAT_AF_END_NAMESPACE
