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


def check_selective(hop, mode):
    """Check the aligned send against both known components, including polarity."""
    rng = np.random.default_rng(532)
    n = 38400
    render = rng.uniform(-.08, .08, n)
    first = .5 * np.r_[np.zeros(160), render[:-160]]
    second = .35 * np.r_[np.zeros(320), render[:-320]]
    local = np.convolve(rng.uniform(-1, 1, n), [.25, .5, .25], "same")

    def send(mic):
        y, t = run(hop, np.column_stack([render, mic]), mode)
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
    y, t = run(hop, z, mode)
    assert t[0] == 1 and t[3] == 2, t
    np.testing.assert_array_equal(y[change-hop:change+hop], z[change-hop:change+hop, 1])
    clean, _ = run(hop, z[change+hop:], mode)
    np.testing.assert_array_equal(y[change+hop:], clean)
    print(f"{mode}, {hop} frames passed the reflection, path change and double-talk checks.")


def check_adaptive(hop):
    """Require echo reduction and a correctly signed local component on the same send."""
    rng = np.random.default_rng(971)
    count = 80000
    switch = 40960
    smooth = [.25, .5, .25]
    render = np.convolve(rng.uniform(-.21, .21, count), smooth, "same")
    voice = np.convolve(rng.uniform(-1, 1, count), smooth, "same")

    def room(source):
        taps = rng.normal(size=560) * np.exp(-np.arange(560) / 110)
        taps[0] = .9 * np.linalg.norm(taps)
        echo = np.convolve(source, np.r_[np.zeros(153), taps])[:count]
        return echo * .46 / np.linalg.norm(taps)

    def send(mic):
        y, t = run(hop, np.column_stack([render, mic]), "adaptive")
        assert not t[:4].any() and t[11] == 0, t
        return y.astype(float)

    def reduction(target, residual):
        return 20 * np.log10(np.linalg.norm(target) / max(np.linalg.norm(residual), 1e-12))

    # The simulated nonlinearities differ from every candidate transfer curve.
    linear = room(render)
    soft = room(.14 * np.tanh(render / .14))
    clipped = room(np.clip(render, -.067, .067))
    moved = linear.copy()
    moved[switch:] = room(render)[switch:]
    noise = rng.normal(0, .0004, count)
    for kind, echo in (("linear", linear), ("soft", soft), ("clip", clipped), ("moved", moved)):
        mic = echo + noise
        y = send(mic)
        # A clean loudspeaker should retain the linear startup behavior.
        if kind == "linear":
            startup = reduction(echo[:16000], y[:16000])
            assert startup > 30, (hop, kind, startup)
        q = slice(switch, switch + 16000)
        loss = reduction(echo[q], y[q])
        assert loss > 30, (hop, kind, loss)
        settled = reduction(echo[-16000:], y[-16000:])
        assert settled > 25, (hop, kind, settled)

        # Start together, then allow time to learn before a second
        # quiet utterance. A dry send and an unconditional mute both fail.
        local = voice * np.std(echo) / np.std(voice) * .5
        mic[:16000] += local[:16000]
        mic[-4800:] += local[-4800:]
        y = send(mic)
        for q, max_echo, min_snr in ((slice(0, 1600), .7, -4), (slice(-4800, None), .1, 8)):
            sources = np.column_stack([local[q], echo[q]])
            gain, leakage = np.linalg.lstsq(sources, y[q], rcond=None)[0]
            snr = reduction(local[q], local[q] - y[q])
            assert 10**(-3 / 20) <= gain <= 10**(3 / 20), (hop, kind, q, gain)
            assert abs(leakage) < max_echo and snr > min_snr, (hop, kind, q, leakage, snr)

    # Invalidate an active bank. No old room, transfer curve or speech hold
    # may survive coordinated recovery, even if the next stream is unrelated.
    z = np.column_stack([render, clipped + noise]).astype("<f4")
    z[switch, 0] = np.nan
    z[switch+hop:, 1] = linear[switch+hop:]
    y, t = run(hop, z, "adaptive")
    assert t[0] == 1 and t[3] == 2, t
    clean, _ = run(hop, z[switch+hop:], "adaptive")
    np.testing.assert_array_equal(y[switch+hop:], clean)
    print(f"adaptive, {hop} frames passed nonlinear, recovery and weak local speech checks.")


def check_dynamic(hop):
    """Test detector memory and an independent quiet onset exactly at a delay jump."""
    rng = np.random.default_rng(6732)
    n, change = 80000, 49152
    t = np.arange(n) / 16000
    # Changing loudspeaker level excites the detector's memory between hops.
    ref = np.convolve(rng.uniform(-.32, .32, n), [.2, .6, .2], "same")
    ref *= .62 + .36 * np.sin(2 * np.pi * (3 * t + .4 * t**2))
    noise = rng.normal(0, .00033, n)

    def room(x, delay, gain):
        h = rng.normal(size=1120) * np.exp(-np.arange(1120) / 215)
        h[0] = gain * np.linalg.norm(h)
        return np.convolve(x, np.r_[np.zeros(delay), h])[:n] * .46 / np.linalg.norm(h)

    def send(d):
        y, stats = run(hop, np.column_stack((ref, d)), "adaptive")
        assert not stats[:4].any() and not stats[11], stats
        return y.astype(float)

    def ratio(x, y):
        return 20 * np.log10(np.linalg.norm(x) / max(np.linalg.norm(y), 1.e-10))

    # The attack, release, knee and compression ratio all differ from the bank.
    shaped = np.empty_like(ref)
    env = 0.
    for i, v in enumerate(ref):
        env += (.012 if v * v > env else .0013) * (v * v - env)
        shaped[i] = v / (1 + env / .0015)**.37
    compressed = shaped.copy()
    dynamic = room(compressed, 197, .85)
    fixed = room(ref, 117, .92)
    other = room(ref, 489, -.58)
    shifted = np.r_[fixed[:change], other[change:]]
    local = np.zeros(n)
    voice = np.convolve(rng.normal(size=16000), np.hanning(17), "same")
    q = slice(change, change + len(voice))
    peak = 0.
    for i, v in enumerate(ref):
        peak = max(abs(v), .999 * peak)
        shaped[i] = v / max(1, peak / .10)**.68
    limited = room(shaped, 231, .7)
    # Generate this room last so the existing fixtures keep their exact inputs.
    moved = np.r_[dynamic[:change], room(compressed, 653, -.65)[change:]]
    for scenario, echo in [("dynamic", dynamic), ("peak", limited), ("shift", shifted), ("both", moved)]:
        y = send(echo + noise)
        for window in (q, slice(-16000, None)):
            loss = ratio(echo[window], y[window])
            assert loss > 30, (hop, scenario, window, loss)
        local[q] = .5 * voice * np.std(echo[q]) / np.std(voice)
        y = send(echo + noise + local)
        # Score both components on the same samples. A muted voice or dry
        # fallback cannot pass even if the total output level looks plausible.
        for window in (slice(change, change + 1600), q):
            sources = np.column_stack((local[window], echo[window]))
            gain, leak = np.linalg.lstsq(sources, y[window], rcond=None)[0]
            snr = ratio(local[window], y[window] - local[window])
            assert 10**(-3 / 20) <= gain <= 10**(3 / 20), (hop, scenario, window, gain)
            if scenario in ("dynamic", "peak"):
                assert abs(leak) < .1 and snr > 10, (hop, window, leak, snr)
            elif scenario == "both":
                max_leak, min_snr = (.20, 0) if window.stop == change + 1600 else (.09, 4)
                assert abs(leak) < max_leak and snr > min_snr, (hop, scenario, window, leak, snr)
            else:
                assert abs(leak) < .3 and snr > -2, (hop, window, leak, snr)

    # A rejected hop must also clear the running compressor envelopes.
    z = np.column_stack((ref, dynamic + noise)).astype("<f4")
    z[change, 1] = np.nan
    y, stats = run(hop, z, "adaptive")
    assert stats[0] == 1 and stats[3] == 2, stats
    clean, _ = run(hop, z[change + hop:], "adaptive")
    np.testing.assert_array_equal(y[change + hop:], clean)

    # Interrupt recovery with a bad render. Neither the temporary path nor
    # its overlapping residual may survive the coordinated reset.
    fault = change + 2048
    z = np.column_stack((ref, moved + noise + local)).astype("<f4")
    z[fault, 0] = np.nan
    y, stats = run(hop, z, "adaptive")
    assert stats[0] == 1 and stats[3] == 2, stats
    clean, _ = run(hop, z[fault + hop:], "adaptive")
    np.testing.assert_array_equal(y[fault + hop:], clean)
    print(f"adaptive, {hop} frames passed compression and simultaneous room and voice changes.")


def check_diffuse(hop):
    """Interrupt learning in a long room, then add a quiet voice as playback resumes."""
    rng = np.random.default_rng(451)
    n = 51200
    ref = np.convolve(rng.normal(size=n), np.hanning(5), "same")
    ref *= .055 / np.std(ref)
    ref[8192:16384] = 0
    taps = rng.normal(size=2200) * np.exp(-np.arange(2200) * 4 / 2200)
    taps[0] = -.55 * np.linalg.norm(taps)
    echo = np.convolve(ref, np.r_[np.zeros(531), taps])[:n] * .45 / np.linalg.norm(taps)
    noise = rng.normal(0, .00055, n)
    start = 16384 + 2304
    q = slice(start, start + 6400)
    voice = np.convolve(rng.normal(size=6400), np.hanning(22), "same")
    local = np.zeros(n)
    local[q] = voice * .5 * np.std(echo[q]) / np.std(voice)

    def send(d):
        y, stats = run(hop, np.column_stack((ref, d)), "adaptive")
        assert not stats[:4].any() and not stats[11], stats
        return y[q].astype(float)

    far = send(echo + noise)
    assert np.linalg.norm(far) < 10**(-25 / 20) * np.linalg.norm(echo[q]), hop
    y = send(echo + noise + local)
    sources = np.column_stack((local[q], echo[q]))
    gain, leak = np.linalg.lstsq(sources, y, rcond=None)[0]
    snr = 20 * np.log10(np.linalg.norm(local[q]) / max(np.linalg.norm(y - local[q]), 1.e-10))
    assert 10**(-3 / 20) <= gain <= 10**(3 / 20), (hop, gain)
    assert abs(leak) < .1 and snr > 3, (hop, leak, snr)
    print(f"adaptive, {hop} frames passed diffuse-room speech and echo checks after a pause.")


if __name__ == "__main__":
    for size in (128, 256):
        for response in ("protect", "selective", "adaptive"):
            check(size, response)
        for response in ("selective", "adaptive"):
            check_selective(size, response)
        check_adaptive(size)
        check_dynamic(size)
        check_diffuse(size)
