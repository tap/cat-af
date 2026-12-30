"""Offline regression checks for the normalized 16 kHz echo processor."""

import subprocess
import sys
from pathlib import Path

import numpy as np

binary = Path(sys.argv[1] if len(sys.argv) > 1 else "./echo-eval").resolve()


def run(hop, samples, mode="protect"):
    z = np.asarray(samples, dtype="<f4")
    p = subprocess.run([binary, str(hop), "detect", mode, "--drain"],
                       input=z.tobytes(), capture_output=True, check=True)
    y = np.frombuffer(p.stdout, dtype="<f4")
    t = np.fromstring(p.stderr.decode(), sep=",")
    assert len(y) == len(z) + hop and len(t) == 15
    assert np.isfinite(y).all() and np.max(abs(y)) <= 1
    return y[hop:], t


def matched(hop, width, level):
    a = b = np.ones(1)
    while len(a) < width:
        a, b = np.r_[a, b], np.r_[a, -b]
    z = np.zeros((2 * hop, 2), dtype="<f4")
    z[0, 0] = 0.05 if width == hop else 0.0125
    z[:width, 1] = a * (0.005 if width == hop else 0.006125)
    z[hop:hop + width, 0] = level * a[::-1]
    return z


def check_restart(hop, rng):
    sample = rng.uniform(-.09, .09, (hop * 12, 2)).astype("<f4")
    clean, _ = run(hop, sample)
    for source in ("mic", "render", "model"):
        prefix = matched(hop, hop, .2 if source == "model" else .1)
        if source == "mic":
            prefix[hop, 1] = np.nan
        elif source == "render":
            prefix[hop, 0] = np.inf
        y, t = run(hop, np.vstack([prefix, sample]))
        dry = np.nan_to_num(prefix[:, 1])
        assert t[3] == 2 and t[int(source == "model")] == 1
        np.testing.assert_array_equal(y[:len(prefix)], dry)
        np.testing.assert_array_equal(y[len(prefix):], clean)


def check_delay(hop, rng):
    # Test both grid-aligned and intermediate lags after silence. The local
    # branch must not open for a pure direct echo in these fixtures.
    ref = rng.uniform(-.08, .08, 4096)
    for prefix in (0, 20 * hop):
        for lag in range(159, 165):
            z = np.zeros((prefix + len(ref), 2))
            z[prefix:, 0] = ref
            z[prefix + lag:, 1] = .5 * ref[:-lag]
            y, t = run(hop, z)
            q = slice(prefix + lag, prefix + lag + 1600)
            loss = 20 * np.log10(np.linalg.norm(z[q, 1]) / np.linalg.norm(y[q]))
            assert t[13] == 0 and loss > 10, (hop, lag, prefix, loss, t)


def check(hop):
    rng = np.random.default_rng(42)
    for n in (1, hop - 1, hop, hop + 1, 2 * hop + 1):
        z = np.zeros((n, 2), dtype="<f4")
        z[-1, 1] = 1
        y, _ = run(hop, z)
        np.testing.assert_array_equal(y, z[:, 1])
    for invalid in (1, 2, 3, 4, 7):
        p = subprocess.run([binary, str(hop)], input=bytes(invalid), capture_output=True)
        assert p.returncode == 2
    for second in sorted({hop, 256}):
        for sign in (-1, 1):
            for exp in range(-24, -7):
                z = np.zeros((2048, 2))
                z[0, 0], z[second, 0], z[0, 1] = sign * 2.**exp, .1, .1
                z[160:, 1] += .5 * z[:-160, 0]
                _, t = run(hop, z)
                assert not t[:4].any() and max(t[5:8]) <= 1 and t[11] == 0
    for width in (32, hop):
        _, t = run(hop, matched(hop, width, .1))
        assert not t[:4].any() and max(t[5:7]) < .801 and t[10] >= 2
    check_restart(hop, rng)
    check_delay(hop, rng)
    print(f"{hop} frames passed the impulse, alignment, reset, lag and drain checks.")


if __name__ == "__main__":
    for size in (128, 256):
        check(size)
