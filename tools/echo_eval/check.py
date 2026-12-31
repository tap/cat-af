"""Offline regression checks for the normalized 16 kHz echo processor."""

import subprocess
import sys
from functools import partial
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


def check_restart(hop, rng, process):
    sample = rng.uniform(-.09, .09, (hop * 12, 2)).astype("<f4")
    clean, _ = process(sample)
    for source in ("mic", "render", "model"):
        prefix = matched(hop, hop, .2 if source == "model" else .1)
        if source == "mic":
            prefix[hop, 1] = np.nan
        elif source == "render":
            prefix[hop, 0] = np.inf
        y, t = process(np.vstack([prefix, sample]))
        dry = np.nan_to_num(prefix[:, 1])
        assert t[3] == 2 and t[int(source == "model")] == 1
        np.testing.assert_array_equal(y[:len(prefix)], dry)
        np.testing.assert_array_equal(y[len(prefix):], clean)


def check_delay(hop, rng, process):
    # Test both grid-aligned and intermediate lags after silence. The local
    # branch must not open for a pure direct echo in these fixtures.
    ref = rng.uniform(-.08, .08, 4096)
    for prefix in (0, 20 * hop):
        for lag in range(159, 165):
            z = np.zeros((prefix + len(ref), 2))
            z[prefix:, 0] = ref
            z[prefix + lag:, 1] = .5 * ref[:-lag]
            y, t = process(z)
            q = slice(prefix + lag, prefix + lag + 1600)
            loss = 20 * np.log10(np.linalg.norm(z[q, 1]) / np.linalg.norm(y[q]))
            assert t[13] == 0 and loss > 10, (hop, lag, prefix, loss, t)


def check(hop, mode):
    process = partial(run, hop, mode=mode)
    rng = np.random.default_rng(42)
    for n in (1, hop - 1, hop, hop + 1, 2 * hop + 1):
        z = np.zeros((n, 2), dtype="<f4")
        z[-1, 1] = 1
        y, _ = process(z)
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
                _, t = process(z)
                assert not t[:4].any() and max(t[5:8]) <= 1 and t[11] == 0
    for width in (32, hop):
        _, t = process(matched(hop, width, .1))
        assert not t[:4].any() and max(t[5:7]) < .801 and t[10] >= 2
    check_restart(hop, rng, process)
    check_delay(hop, rng, process)
    print(f"{mode}, {hop} frames passed the impulse, alignment, reset, lag and drain checks.")


def check_selective(hop):
    """Check the aligned send against both known components, including polarity."""
    rng = np.random.default_rng(532)
    n = 38400
    render = rng.uniform(-.08, .08, n)
    first = .5 * np.r_[np.zeros(160), render[:-160]]
    second = .35 * np.r_[np.zeros(320), render[:-320]]
    local = np.convolve(rng.uniform(-1, 1, n), [.25, .5, .25], "same")

    def send(mic):
        y, t = run(hop, np.column_stack([render, mic]), "selective")
        assert not t[:4].any() and t[11] == 0, t
        return y.astype(float)

    for reflection in (.75, 1.):
        echo = first + .5 * reflection * np.r_[np.zeros(320), render[:-320]]
        q = slice(160, 1760)
        y = send(echo)
        attenuation = 20 * np.log10(np.linalg.norm(echo[q]) / max(np.linalg.norm(y[q]), 1e-12))
        assert attenuation > 20, (hop, reflection, attenuation)

    # Classifying the new voice as echo can make a level-only test pass.
    # Fit a signed coefficient per source and also bound all remaining error.
    change = 24576
    near = np.zeros(n)
    windows = []
    for start, level in ((change, .005), (change + 4000, .023)):
        q = slice(start, start + 1600)
        near[q] = local[q] * level / np.std(local[q])
        windows.append(q)
    for kind in ("twin", "reversed", "moved", "disconnected", "uncoupled"):
        echo = first.copy()
        if kind == "twin":
            echo += second
        elif kind == "reversed":
            echo[change:] *= -1
        elif kind == "moved":
            echo[change:] = second[change:]
        elif kind == "disconnected":
            echo[change:] = 0
        else:
            echo.fill(0)
        y = send(near + echo)
        for q in windows:
            sources = np.column_stack([near[q], echo[q]])
            voice_gain, echo_gain = np.linalg.lstsq(sources, y[q], rcond=None)[0]
            error = np.linalg.norm(y[q] - near[q]) / np.linalg.norm(near[q])
            assert 10**(-3 / 20) <= voice_gain <= 10**(3 / 20), (hop, kind, q, voice_gain)
            assert abs(echo_gain) < .1 and error < .7, (hop, kind, q, echo_gain, error)

    # Weak voice through unrelated render, including start and sustained speech.
    for start in (0, 12288):
        q = slice(start, start + 16000)
        weak = np.zeros(n)
        weak[q] = local[q] * .0025 / np.std(local[q])
        y = send(weak)
        np.testing.assert_allclose(y[q], weak[q], atol=1e-6)

    # A fault after the single-tap path has locked must clear its queued send.
    z = np.column_stack([render, first]).astype("<f4")
    z[change, 0] = np.inf
    y, t = run(hop, z, "selective")
    assert t[0] == 1 and t[3] == 2, t
    np.testing.assert_array_equal(y[change-hop:change+hop], z[change-hop:change+hop, 1])
    clean, _ = run(hop, z[change+hop:], "selective")
    np.testing.assert_array_equal(y[change+hop:], clean)
    print(f"selective, {hop} frames passed the reflection, path change and double-talk checks.")


if __name__ == "__main__":
    for size in (128, 256):
        for response in ("protect", "selective"):
            check(size, response)
        check_selective(size)
