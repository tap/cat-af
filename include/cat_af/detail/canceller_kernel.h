/// @file canceller_kernel.h
/// @brief The canceller's arithmetic between its transforms: the Kalman core's and the NLMS core's
/// per-bin loops and the sums its latch and rescues read, compiled in the core
/// (src/canceller.cpp) at contraction off, in float and in double.
//
// Copyright 2026 Timothy Place
//
// In the compiled core and not the header, so that no caller's flags can fuse a multiply-add:
// with the transforms, which are compiled too, a canceller's output bits are then a function of
// its input and its design alone, on every target whose arithmetic rounds correctly
// (canceller.h's card). Each function is MuTap's expression as `fd_kalman.h`, `fdaf.h` and
// `postfilter.h` write it, at c6ce7a7 (NOTICE.md), associated as they are. A spectrum is B + 1 bins held as
// MuTap's transform gives them, the conjugate of catenae's, its imaginary parts negated at each
// transform: bin 0 is DC and bin B Nyquist, each through its real part alone; the sums across
// bins run DC, Nyquist, then bins 1 to B - 1, but where MuTap sums an array of B + 1 powers,
// which it runs from bin 0 to bin B. `half` is B throughout.

#ifndef CAT_AF_DETAIL_CANCELLER_KERNEL_H
#define CAT_AF_DETAIL_CANCELLER_KERNEL_H

#include <cstddef>

#include "cat_af/canceller_design.h"
#include "cat_af/namespace.h"
#include "catenae/sample_format.h"

CAT_AF_BEGIN_NAMESPACE


namespace detail {

    /// The sum of the squares of n values, in order.
    template <typename T>
    T canceller_energy(const T* x, std::size_t n) noexcept;

    /// The sum of the squares of n values `stride` apart, in order.
    template <typename T>
    T canceller_energy_strided(const T* x, std::size_t n, std::size_t stride) noexcept;

    /// The sum of n values, in order.
    template <typename T>
    T canceller_sum(const T* x, std::size_t n) noexcept;

    /// Each partition's variance at reset, `partitions` of `bins` for each of `refs` references:
    /// `initial` in the first, times `decay` from one to the next.
    template <typename T>
    void canceller_reset_variance(T* variance, std::size_t refs, std::size_t partitions, std::size_t bins, T initial,
                                  T decay) noexcept;

    /// The uncertainty lift: each variance raised to at least its value at reset.
    template <typename T>
    void canceller_reinflate(T* variance, std::size_t refs, std::size_t partitions, std::size_t bins, T initial,
                             T decay) noexcept;

    /// The novelty discount of one hop: the coherence of the newest spectrum with the one before,
    /// smoothed, and each bin's discount 1 - |coherence|^2, between `floor` and 1.
    template <typename T>
    void canceller_novelty(const catenae::complex<T>* newest, const catenae::complex<T>* previous,
                           catenae::complex<T>* numerator, T* denominator, T* discount, std::size_t half,
                           const canceller_numbers<T>& n) noexcept;

    /// The narrowband guard's test of one hop: whether the references' power, summed bin by bin
    /// over the `refs` spectra `stride` apart from u, is above the regularization and its four
    /// largest bins hold more than `guard` of it.
    template <typename T>
    bool canceller_concentrated(const catenae::complex<T>* u, std::size_t stride, std::size_t refs, std::size_t half,
                                T guard, T regularization) noexcept;

    /// y += a b, bin by bin.
    template <typename T>
    void canceller_mac(catenae::complex<T>* y, const catenae::complex<T>* a, const catenae::complex<T>* b,
                       std::size_t half) noexcept;

    /// Each bin's innovation power before the partitions: the near-end power, or the error's own
    /// where the transient floor takes it, plus the regularization.
    template <typename T>
    void canceller_floor(T* denominator, const T* noise, const catenae::complex<T>* error, std::size_t half,
                         const canceller_numbers<T>& n) noexcept;

    /// One partition's prediction: its variance by A^2 and (1 - A^2) |W|^2, and |U|^2 times it
    /// into each bin's innovation power.
    template <typename T>
    void canceller_predict(T* variance, T* denominator, const catenae::complex<T>* u, const catenae::complex<T>* w,
                           std::size_t half, T a2, T q) noexcept;

    /// One partition's correction: W += (P / denominator) conj(U) E, and P times 1 less half the gain
    /// times |U|^2 and the discount (1 where `discount` is null). With `limit`, the denominator
    /// for both updates is at least P / 6400.
    template <typename T>
    void canceller_correct(catenae::complex<T>* w, T* variance, const T* denominator, const catenae::complex<T>* u,
                           const catenae::complex<T>* error, const T* discount, std::size_t half, bool limit) noexcept;

    /// One partition's covariance between two references, the coupled Kalman core's: predicted
    /// by A^2, and its term, 2 Re(U_0 P_01 conj(U_1)), into each bin's innovation power; a
    /// covariance of 0 adds nothing.
    template <typename T>
    void canceller_coupled_predict(catenae::complex<T>* covariance, T* denominator, const catenae::complex<T>* u0,
                                   const catenae::complex<T>* u1, std::size_t half, T a2) noexcept;

    /// Each bin's innovation power held to at least its floor, the floor formed again as
    /// `canceller_floor` forms it; a power not a number is held at it too.
    template <typename T>
    void canceller_hold_floor(T* denominator, const T* noise, const catenae::complex<T>* error, std::size_t half,
                              const canceller_numbers<T>& n) noexcept;

    /// One partition's coupled correction of two references: each reference's own terms as
    /// `canceller_correct` forms them, then, where the covariance is not 0, its terms; the
    /// covariance downdated by the gains of both, and held to the product of the variances. The
    /// discount is the least of the two (1 where they are null). With `limit`, a single floor applies
    /// to the pair, their variances and the covariance in each bin.
    template <typename T>
    void canceller_coupled_correct(catenae::complex<T>* w0, catenae::complex<T>* w1, T* variance0, T* variance1,
                                   catenae::complex<T>* covariance, const T* denominator, const catenae::complex<T>* u0,
                                   const catenae::complex<T>* u1, const catenae::complex<T>* error, const T* discount0,
                                   const T* discount1, std::size_t half, bool limit) noexcept;

    /// The near-end power, smoothed by `beta` toward the error's.
    template <typename T>
    void canceller_smooth_noise(T* noise, const catenae::complex<T>* error, std::size_t half, T beta) noexcept;

    /// Limit the estimate and residual independently after subtraction.
    /// @return whether the raw powers are finite and an over-range estimate
    /// has at most four times the microphone energy.
    template <typename T>
    bool canceller_safe_bank(T* estimate, T* residual, std::size_t frames, std::size_t stride, T mic) noexcept;

    /// The receive tracker's floor, falling fast and rising slowly, moved by a hop's power.
    /// @return whether the hop is receive-active: its power above the floor times `ratio`.
    template <typename T>
    bool canceller_receive(T& floor, T power, T ratio) noexcept;

    /// A hop's power smoothed by `beta`.
    template <typename T>
    void canceller_smooth_power(T& smoothed, T power, T beta) noexcept;

    /// Whether the main residual's smoothed power is not within `ratio` of the shadow's.
    template <typename T>
    bool canceller_shadow_wins(T main, T shadow, T ratio, T regularization) noexcept;

    /// The explained ratio: the estimate's power over the microphone's, plus 1e-20.
    template <typename T>
    T canceller_explained(T estimate, T microphone) noexcept;

    /// The shadow ratio D: the main residual's smoothed power over the shadow's plus 1e-30, or 1
    /// where neither is above 1e-30.
    template <typename T>
    T canceller_shadow_ratio(T main, T shadow) noexcept;

    /// One spectrum's power into each bin's regressor power, `norm`.
    template <typename T>
    void canceller_nlms_norm(T* norm, const catenae::complex<T>* u, std::size_t half) noexcept;

    /// Each bin's regressor power smoothed by `alpha` toward `norm`. @return its mean over the
    /// bins.
    template <typename T>
    T canceller_nlms_power(T* power, const T* norm, std::size_t half, T alpha) noexcept;

    /// One lag's auto-spectrum smoothed by `a` toward |U|^2.
    template <typename T>
    void canceller_nlms_auto(T* spectrum, const catenae::complex<T>* u, std::size_t half, T a) noexcept;

    /// The transient gate, and the error's spectrum smoothed: whether the error hop's power is
    /// past `ratio` times the smoothed power before it, debiased by `weight`; then `weight` and
    /// the spectrum moved by `a`.
    template <typename T>
    bool canceller_nlms_transient(T* smoothed, T& weight, const catenae::complex<T>* error, std::size_t half, T a,
                                  T ratio) noexcept;

    /// One lag's cross-spectrum conj(U) E smoothed by `a`, and its coherent power, |cross|^2 over
    /// the lag's auto-spectrum, into `explained`.
    template <typename T>
    void canceller_nlms_cross(catenae::complex<T>* cross, const T* spectrum, const catenae::complex<T>* u,
                              const catenae::complex<T>* error, std::size_t half, T a, T& explained) noexcept;

    /// The IPC: the coherent fraction `explained` over the smoothed error's power, corrected for
    /// the chance level of `cells` partitions over the smoother's mass; 0 until it carries
    /// information.
    template <typename T>
    T canceller_nlms_ipc(T explained, const T* smoothed, std::size_t half, T weight, T a, std::size_t cells) noexcept;

    /// Each bin's step: the step, scaled by the IPC squared where the design says, over the
    /// regressor power plus the absolute and the relative regularization.
    template <typename T>
    void canceller_nlms_factor(T* factor, const T* power, std::size_t half, const canceller_numbers<T, nlms>& n, T ipc,
                               T mean) noexcept;

    /// One partition's update: W += factor conj(U) E.
    template <typename T>
    void canceller_nlms_update(catenae::complex<T>* w, const T* factor, const catenae::complex<T>* u,
                               const catenae::complex<T>* error, std::size_t half) noexcept;

// The two formats compiled in src/canceller.cpp, declared so that no image instantiates one of
// its own; nothing else is compiled.
/// Each function above in T, declared (undefined after use).
#define CAT_AF_CANCELLER_EXTERN(T)                                                                                     \
    extern template T    canceller_energy<T>(const T*, std::size_t) noexcept;                                          \
    extern template T    canceller_energy_strided<T>(const T*, std::size_t, std::size_t) noexcept;                     \
    extern template T    canceller_sum<T>(const T*, std::size_t) noexcept;                                             \
    extern template void canceller_reset_variance<T>(T*, std::size_t, std::size_t, std::size_t, T, T) noexcept;        \
    extern template void canceller_reinflate<T>(T*, std::size_t, std::size_t, std::size_t, T, T) noexcept;             \
    extern template void canceller_novelty<T>(const catenae::complex<T>*, const catenae::complex<T>*,                  \
                                              catenae::complex<T>*, T*, T*, std::size_t,                               \
                                              const canceller_numbers<T>&) noexcept;                                   \
    extern template bool canceller_concentrated<T>(const catenae::complex<T>*, std::size_t, std::size_t, std::size_t,  \
                                                   T, T) noexcept;                                                     \
    extern template void canceller_mac<T>(catenae::complex<T>*, const catenae::complex<T>*,                            \
                                          const catenae::complex<T>*, std::size_t) noexcept;                           \
    extern template void canceller_floor<T>(T*, const T*, const catenae::complex<T>*, std::size_t,                     \
                                            const canceller_numbers<T>&) noexcept;                                     \
    extern template void canceller_predict<T>(T*, T*, const catenae::complex<T>*, const catenae::complex<T>*,          \
                                              std::size_t, T, T) noexcept;                                             \
    extern template void canceller_correct<T>(catenae::complex<T>*, T*, const T*, const catenae::complex<T>*,          \
                                              const catenae::complex<T>*, const T*, std::size_t, bool) noexcept;       \
    extern template void canceller_coupled_predict<T>(catenae::complex<T>*, T*, const catenae::complex<T>*,            \
                                                      const catenae::complex<T>*, std::size_t, T) noexcept;            \
    extern template void canceller_hold_floor<T>(T*, const T*, const catenae::complex<T>*, std::size_t,                \
                                                 const canceller_numbers<T>&) noexcept;                                \
    extern template void canceller_coupled_correct<T>(catenae::complex<T>*, catenae::complex<T>*, T*, T*,              \
                                                      catenae::complex<T>*, const T*, const catenae::complex<T>*,      \
                                                      const catenae::complex<T>*, const catenae::complex<T>*,          \
                                                      const T*, const T*, std::size_t, bool) noexcept;                 \
    extern template void canceller_smooth_noise<T>(T*, const catenae::complex<T>*, std::size_t, T) noexcept;           \
    extern template bool canceller_safe_bank<T>(T*, T*, std::size_t, std::size_t, T) noexcept;                         \
    extern template bool canceller_receive<T>(T&, T, T) noexcept;                                                      \
    extern template void canceller_smooth_power<T>(T&, T, T) noexcept;                                                 \
    extern template bool canceller_shadow_wins<T>(T, T, T, T) noexcept;                                                \
    extern template T    canceller_explained<T>(T, T) noexcept;                                                        \
    extern template T    canceller_shadow_ratio<T>(T, T) noexcept;                                                     \
    extern template void canceller_nlms_norm<T>(T*, const catenae::complex<T>*, std::size_t) noexcept;                 \
    extern template T    canceller_nlms_power<T>(T*, const T*, std::size_t, T) noexcept;                               \
    extern template void canceller_nlms_auto<T>(T*, const catenae::complex<T>*, std::size_t, T) noexcept;              \
    extern template bool canceller_nlms_transient<T>(T*, T&, const catenae::complex<T>*, std::size_t, T, T) noexcept;  \
    extern template void canceller_nlms_cross<T>(catenae::complex<T>*, const T*, const catenae::complex<T>*,           \
                                                 const catenae::complex<T>*, std::size_t, T, T&) noexcept;             \
    extern template T    canceller_nlms_ipc<T>(T, const T*, std::size_t, T, T, std::size_t) noexcept;                  \
    extern template void canceller_nlms_factor<T>(T*, const T*, std::size_t, const canceller_numbers<T, nlms>&, T,     \
                                                  T) noexcept;                                                         \
    extern template void canceller_nlms_update<T>(catenae::complex<T>*, const T*, const catenae::complex<T>*,          \
                                                  const catenae::complex<T>*, std::size_t) noexcept;

    CAT_AF_CANCELLER_EXTERN(float)
    CAT_AF_CANCELLER_EXTERN(double)

#undef CAT_AF_CANCELLER_EXTERN

} // namespace detail


CAT_AF_END_NAMESPACE

#endif // CAT_AF_DETAIL_CANCELLER_KERNEL_H
