/* @file cat_af_manifest.h
 * @brief cat-af's C ABI manifest: the cancellers' sections of catenae's, each a notebook's,
 * CAT_AF_C_<NOTEBOOK>(X, J, M, D, P, R, K, Y, B, BK, Q, E). catenae's capi/catenae_manifest.h says
 * what each kind of row and each column is.
 *
 * Copyright 2026 Timothy Place
 */
#ifndef CAT_AF_CAPI_CAT_AF_MANIFEST_H
#define CAT_AF_CAPI_CAT_AF_MANIFEST_H

/* clang-format off */

/* notebooks/echo.ipynb: the chains of examples/echo.h, the far end and the microphone in and the send out, at
   16 kHz and at 48 kHz, and each canceller alone, the far end, the residual and the estimate out; each with
   what its stages report and the canceller's estimate of the path. */
#define CAT_AF_C_ECHO(X, J, M, D, P, R, K, Y, B, BK, Q, E) \
    X(echo_path, float, 2, float, 1, 192, 16, 100736, 16, 35392, 16, echo_path) \
    X(echo_path_48k, float, 2, float, 1, 192, 16, 121280, 16, 35392, 16, echo_path_48k) \
    X(echo_canceller, float, 2, float, 3, 128, 16, 36160, 16, 7744, 16, echo_canceller) \
    X(echo_canceller_48k, float, 2, float, 3, 128, 16, 56704, 16, 7744, 16, echo_canceller_48k) \
    R(echo_path, canceller, float, 5) \
    R(echo_path, suppressor, float, 4) \
    R(echo_path, path, float, 1024) \
    R(echo_path_48k, canceller, float, 5) \
    R(echo_path_48k, suppressor, float, 4) \
    R(echo_path_48k, path, float, 2048) \
    R(echo_canceller, canceller, float, 5) \
    R(echo_canceller, path, float, 1024) \
    R(echo_canceller_48k, canceller, float, 5) \
    R(echo_canceller_48k, path, float, 2048)

/* notebooks/feedback.ipynb: the loop of examples/feedback.h, its guard's thresholds set and read and its
   events; bare cancellers at a hop of 64 frames and 4 partitions, the reference and the microphone in and the
   reference, the residual and the estimate out, each made from numbers; and the loops of a talker who pauses,
   each core made from numbers. */
#define CAT_AF_C_FEEDBACK(X, J, M, D, P, R, K, Y, B, BK, Q, E) \
    X(feedback, float, 1, float, 1, 384, 16, 62400, 16, 16640, 16, feedback) \
    X(naive, float, 2, float, 3, 64, 16, 8768, 16, 2368, 16, naive) \
    X(pem, float, 2, float, 3, 128, 16, 18496, 16, 15360, 16, pem) \
    X(pem_warped, float, 2, float, 3, 128, 16, 15296, 16, 11264, 16, pem_warped) \
    X(pem_kalman, float, 2, float, 3, 128, 16, 19008, 16, 15360, 16, pem_kalman) \
    X(loop_kalman, float, 1, float, 1, 192, 16, 43968, 16, 16640, 16, loop_kalman) \
    X(loop_nlms, float, 1, float, 1, 128, 16, 49664, 16, 16640, 16, loop_nlms) \
    P(feedback, gain, float) \
    P(feedback, d_threshold, float) \
    P(feedback, a_threshold, float) \
    R(feedback, guard, float, 13) \
    R(feedback, path, float, 1024) \
    E(feedback, begin_soundcheck) \
    E(feedback, end_soundcheck) \
    E(feedback, clear) \
    M(naive, make, (double relative_regularization, int ipc_step_scaling, double transient_freeze_ratio), \
      (relative_regularization, ipc_step_scaling, transient_freeze_ratio)) \
    M(pem, make, (int ipc_step_scaling, double transient_freeze_ratio), (ipc_step_scaling, transient_freeze_ratio)) \
    M(pem_warped, make, (int ipc_step_scaling), (ipc_step_scaling)) \
    M(pem_kalman, make, (double transient_floor), (transient_floor)) \
    M(loop_kalman, make, (double transient_floor, double gain), (transient_floor, gain)) \
    M(loop_nlms, make, (int gated, double gain), (gated, gain)) \
    R(naive, path, float, 256) \
    R(naive, ipc, float, 1) \
    R(pem, path, float, 256) \
    R(pem, ipc, float, 1) \
    R(pem_warped, path, float, 256) \
    R(pem_kalman, path, float, 256)

/* Every section. */
#define CAT_AF_C_MANIFEST(X, J, M, D, P, R, K, Y, B, BK, Q, E) \
    CAT_AF_C_ECHO(X, J, M, D, P, R, K, Y, B, BK, Q, E) \
    CAT_AF_C_FEEDBACK(X, J, M, D, P, R, K, Y, B, BK, Q, E)

/* clang-format on */

#endif // CAT_AF_CAPI_CAT_AF_MANIFEST_H
