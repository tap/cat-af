"""Offline regression checks for the normalized 16 kHz echo processor."""

import subprocess
import sys
from copy import deepcopy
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


def one_pole(x):
    filtered = np.empty_like(x)
    state = 0.
    for i, v in enumerate(x):
        state = .9 * state + v
        filtered[i] = state
    return filtered


def check_startup(hop, render, linear, noise, switch, seed, taps):
    def reduction(target, residual):
        return 20 * np.log10(np.linalg.norm(target) / max(np.linalg.norm(residual), 1e-12))

    # A cold clip or a coordinated restart can begin in the middle of
    # playback. The echo from before the cut must not be treated as speech.
    for restart in (False, True):
        z = np.column_stack((render, linear + noise))
        if restart:
            z[switch, 0] = np.nan
            start = switch + 2 * hop
            target = linear[start:start + 16000]
        else:
            z = z[switch:]
            start = 0
            target = linear[switch:switch + 16000]
        scores = []
        for response in ("selective", "adaptive"):
            y, stats = run(hop, z, response)
            assert stats[0] == int(restart) and stats[3] == 2 * int(restart), stats
            scores.append(reduction(target, y[start:start + len(target)]))
        assert scores[1] > 15 and scores[1] >= scores[0] - .2, (seed, hop, restart, scores)

    if seed not in (971, 975):
        return

    # The first arrival can be much weaker than a later reflection.
    # Use the same room tail and the same microphone noise on each run.
    norm = np.linalg.norm(taps)
    for gap, fraction in ((48, .3), (96, .15), (96, .3), (96, .5)):
        path = taps.copy()
        path[:gap] = 0
        path[0], path[gap] = fraction * norm, .9 * norm
        echo = np.convolve(render[:20000], np.r_[np.zeros(153), path])[:20000] * .46 / np.linalg.norm(path)
        for prefix in (0, 4096):
            ref = np.r_[np.zeros(prefix), render[:20000]]
            mic = np.r_[np.zeros(prefix), echo] + noise[:len(ref)]
            y, stats = run(hop, np.column_stack((ref, mic)), "adaptive")
            assert not stats[:4].any() and not stats[11], stats
            loss = reduction(echo[:16000], y[prefix:prefix + 16000])
            assert loss > 30, (hop, gap, fraction, prefix, loss)
    print(f"adaptive, {hop} frames passed weaker direct arrival checks at seed {seed}.")

    def backgrounds(length, rms, prefix):
        white = noise[:length] * (rms / .0004)
        yield "white", white
        if prefix:
            for muted in (256, 2048, prefix):
                gated = white.copy()
                gated[:muted] = 0
                yield f"muted {muted}", gated

        # Keep the same draw. First differences have much lower power
        # than the microphone in both of these room noise models.
        smooth = np.convolve(white, [.25, .5, .25], "same")
        shapes = [("smoothed", smooth), ("one-pole", one_pole(white))]
        if not prefix:
            # Both have negative short-lag correlation, like the quiet
            # speech probe below. Neither should open the whole send.
            band = np.hanning(33) * np.cos(2 * np.pi * 3000 * np.arange(33) / 16000)
            shapes.extend([("difference", np.r_[0., np.diff(white)]),
                           ("band", np.convolve(white, band, "same"))])
        for kind, shaped in shapes:
            yield kind, shaped * (rms / np.sqrt(np.mean(shaped**2)))

    # Keep the same first-second attenuation requirement at every level.
    for rms in (.0015, .002, .0032):
        for prefix in (0, 4096):
            ref = np.r_[np.zeros(prefix), render[:20000]]
            echo = np.r_[np.zeros(prefix), linear[:20000]]
            for kind, background in backgrounds(len(ref), rms, prefix):
                y, stats = run(hop, np.column_stack((ref, echo + background)), "adaptive")
                assert not stats[:4].any() and not stats[11], stats
                startup = reduction(linear[:16000], y[prefix:prefix + 16000])
                assert startup > 30, (hop, kind, rms, prefix, startup)

    # A quiet fricative can have about the same RMS as the noise control.
    # Concentrate it in a band and require a signed local component, while
    # retaining the first-100-ms leakage limit from the weak onset test.
    for frequency in (2800, 3200):
        band = np.hanning(33) * np.cos(2 * np.pi * frequency * np.arange(33) / 16000)
        white = np.random.default_rng(2201).normal(size=4800)
        quiet = np.convolve(white, band, "same")
        quiet = quiet * .003 / np.std(quiet)
        mic = linear[:4800] + quiet + noise[:4800]
        y, stats = run(hop, np.column_stack((render[:4800], mic)), "adaptive")
        assert not stats[:4].any() and not stats[11], stats
        for stop in (1600, 4800):
            sources = np.column_stack((quiet[:stop], linear[:stop]))
            gain, leak = np.linalg.lstsq(sources, y[:stop], rcond=None)[0]
            assert 10**(-3 / 20) <= gain <= 10**(3 / 20), (hop, frequency, stop, gain)
            assert abs(leak) < .7, (hop, frequency, stop, leak)
    print(f"adaptive, {hop} frames passed quiet band-limited startup checks at seed {seed}.")
    print(f"adaptive, {hop} frames passed noisy startup and mid-playback restart checks at seed {seed}.")


def check_adaptive(hop, seed=971):
    """Require echo reduction and a correctly signed local component on the same send."""
    rng = np.random.default_rng(seed)
    count = 80000
    switch = 40960
    smooth = [.25, .5, .25]
    render = np.convolve(rng.uniform(-.21, .21, count), smooth, "same")
    voice = np.convolve(rng.uniform(-1, 1, count), smooth, "same")

    def impulse():
        return rng.normal(size=560) * np.exp(-np.arange(560) / 110)

    def room(source, taps):
        taps = taps.copy()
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
    taps = impulse()
    linear = room(render, taps)
    soft = room(.14 * np.tanh(render / .14), impulse())
    clipped = room(np.clip(render, -.067, .067), impulse())
    moved = linear.copy()
    moved[switch:] = room(render, impulse())[switch:]
    noise = rng.normal(0, .0004, count)
    if 971 <= seed <= 995 or seed in (1375, 1475):
        check_startup(hop, render, linear, noise, switch, seed, taps)

    # With amplifier gain the microphone can stay louder than a quiet
    # reference forever. Check the latch as well as the actual send.
    if 971 <= seed <= 973:
        for scale in (.45, .6, .9):
            echo = scale * linear
            samples = np.column_stack((.1 * render, echo + noise))
            y, stats = run(hop, samples, "adaptive")
            assert not stats[:4].any() and not stats[11] and stats[8], (seed, hop, scale, stats)
            attenuation = reduction(echo[-16000:], y[-16000:])
            assert attenuation > 25, (seed, hop, scale, attenuation)
            if scale >= .6:
                assert attenuation > 30, (seed, hop, scale, attenuation)

        # Do not buy convergence by muting a louder local talker.
        echo = .6 * linear
        near = np.zeros(count)
        near[:16000] = .03 * voice[:16000] / np.std(voice[:16000])
        y, stats = run(hop, np.column_stack((.1 * render, echo + noise + near)), "adaptive")
        assert not stats[:4].any() and not stats[11] and stats[8], stats
        for stop in (1600, 16000):
            sources = np.column_stack((near[:stop], echo[:stop]))
            gain = np.linalg.lstsq(sources, y[:stop], rcond=None)[0][0]
            assert 10**(-3 / 20) <= gain <= 10**(3 / 20), (seed, hop, stop, gain)
        assert reduction(echo[-16000:], y[-16000:]) > 30, (seed, hop)
        print(f"adaptive, {hop} frames passed quiet playback with path gain at seed {seed}.")

    for kind, echo in (("linear", linear), ("soft", soft), ("clip", clipped), ("moved", moved)):
        mic = echo + noise
        y = send(mic)
        # A clean loudspeaker should retain the linear startup behavior.
        if kind == "linear":
            startup = reduction(echo[:16000], y[:16000])
            assert startup > 30, (seed, hop, kind, startup)
        q = slice(switch, switch + 16000)
        loss = reduction(echo[q], y[q])
        assert loss > 30, (seed, hop, kind, loss)
        settled = reduction(echo[-16000:], y[-16000:])
        assert settled > 25, (seed, hop, kind, settled)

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
            assert 10**(-3 / 20) <= gain <= 10**(3 / 20), (seed, hop, kind, q, gain)
            assert abs(leakage) < max_echo and snr > min_snr, (seed, hop, kind, q, leakage, snr)

    # Leave the room unchanged. An independent local source with the same
    # spectrum as the render can disturb the filter without moving the room.
    # Check each 250 ms separately so that a late mute cannot average out.
    for level in (.7, 1., 1.4):
        local = np.zeros(count)
        local[48000:] = voice[48000:] * np.std(linear) / np.std(voice) * level
        y = send(linear + noise + local)
        for start in range(48000, count, 4000):
            q = slice(start, start + 4000)
            sources = np.column_stack((local[q], linear[q]))
            gain, leak = np.linalg.lstsq(sources, y[q], rcond=None)[0]
            assert 10**(-3 / 20) <= gain <= 10**(3 / 20), (seed, hop, level, start, gain)
            assert abs(leak) < .1, (seed, hop, level, start, leak)

    # Invalidate an active bank. No old room, transfer curve or speech hold
    # may survive coordinated recovery, even if the next stream is unrelated.
    z = np.column_stack([render, clipped + noise]).astype("<f4")
    z[switch, 0] = np.nan
    z[switch+hop:, 1] = linear[switch+hop:]
    y, t = run(hop, z, "adaptive")
    assert t[0] == 1 and t[3] == 2, t
    clean, _ = run(hop, z[switch+hop:], "adaptive")
    np.testing.assert_array_equal(y[switch+hop:], clean)
    print(f"adaptive, {hop} frames passed nonlinear, recovery and weak local speech checks at seed {seed}.")


def check_shared_band(hop):
    """A level change and speech in the playback band need not imply a new room."""
    for width in (9, 17, 25):
        rng = np.random.default_rng(5234)
        count = 80000

        def source(rms):
            x = np.convolve(rng.normal(size=count), np.hanning(width), "same")
            return x * rms / np.std(x)

        render = source(.06)
        local = source(.04)
        local[:48000] = 0
        render[48000:] *= .1
        taps = rng.normal(size=640) * np.exp(-np.arange(640) / 128)
        taps[0] = np.linalg.norm(taps) * .8
        echo = np.convolve(render, np.r_[np.zeros(160), taps])[:count] * .46 / np.linalg.norm(taps)
        mic = echo + local + rng.normal(0, .0004, count)
        y, stats = run(hop, np.column_stack((render, mic)), "adaptive")
        assert not stats[:4].any() and not stats[11], stats
        for start in range(48000, count, 4000):
            q = slice(start, start + 4000)
            sources = np.column_stack((local[q], echo[q]))
            gain, leak = np.linalg.lstsq(sources, y[q], rcond=None)[0]
            error = np.linalg.norm(local[q] - y[q])
            assert 10**(-3 / 20) <= gain <= 10**(3 / 20), (hop, width, start, gain)
            assert abs(leak) < .1 and error < .1 * np.linalg.norm(local[q]), (hop, width, start, leak, error)
    print(f"adaptive, {hop} frames passed simultaneous playback fade and low-band speech.")


def check_shared_pitch(hop, seed):
    """Briefly matching pitches must not displace a correctly fitted echo."""
    rng = np.random.default_rng(seed)
    count, start, delay = 64000, 48000, 160

    def source(rms):
        x = np.convolve(rng.normal(size=count), np.hanning(9), "same")
        return x * rms / np.std(x)

    render, local = source(.06), source(.04)
    local[:start] = 0
    # Same frequency, different phase, independent broadband components.
    t = np.arange(768) / 16000
    render[start - delay:start - delay + len(t)] += .08 * np.sin(2 * np.pi * 440 * t)
    local[start:start + len(t)] += .08 * np.cos(2 * np.pi * 440 * t)
    taps = rng.normal(size=640) * np.exp(-np.arange(640) / 128)
    taps[0] = np.linalg.norm(taps) * .8
    echo = np.convolve(render, np.r_[np.zeros(delay), taps])[:count] * .46 / np.linalg.norm(taps)
    mic = echo + local + rng.normal(0, .0004, count)
    y, stats = run(hop, np.column_stack((render, mic)), "adaptive")
    assert not stats[:4].any() and not stats[11], stats
    q = slice(start, start + 4000)
    gain, leak = np.linalg.lstsq(np.column_stack((local[q], echo[q])), y[q], rcond=None)[0]
    error = np.linalg.norm(local[q] - y[q])
    assert 10**(-3 / 20) <= gain <= 10**(3 / 20), (hop, gain)
    assert abs(leak) < .1 and error < .1 * np.linalg.norm(local[q]), (hop, leak, error)
    print(f"adaptive, {hop} frames passed shared pitch in a stationary room at seed {seed}.")


def check_handoff(hop, seed, width=25, *, tapered=False):
    """A temporary predictor must not sustain an echo after the normal send recovers."""
    rng = np.random.default_rng(seed)
    n = 80000
    start = 49152 + rng.integers(1, 256)
    t = np.arange(n) / 16000
    source = np.convolve(rng.uniform(-.32, .32, n), [.2, .6, .2], "same")
    filtered = np.convolve(source, np.hanning(width), "same")
    filtered *= np.linalg.norm(source) / np.linalg.norm(filtered)
    render = filtered * (.62 + .36 * np.sin(2 * np.pi * (3 * t + .4 * t**2)))
    noise = rng.normal(0, .00033, n)

    def room(delay, gain):
        taps = rng.normal(size=1120) * np.exp(-np.arange(1120) / 215)
        taps[0] = gain * np.linalg.norm(taps)
        return np.convolve(render, np.r_[np.zeros(delay), taps])[:n] * .46 / np.linalg.norm(taps)

    before = room(rng.integers(90, 220), .92)
    after = room(rng.integers(380, 780), -.58)
    echo = np.r_[before[:start], after[start:]]
    voice = np.convolve(rng.normal(size=16000), np.hanning(17), "same")
    q = slice(start, start + len(voice))
    local = np.zeros(n)
    local[q] = .5 * voice * np.std(echo[q]) / np.std(voice)
    if tapered:
        # Preserve the same level and room as the sustained talker.
        # A pause in these off-grid onsets used to cut the voice short.
        q = slice(start, start + 1600)
        local[q.stop - 128:q.stop] *= np.cos(np.linspace(0, np.pi / 2, 128))**2
        local[q.stop:] = 0
    y, stats = run(hop, np.column_stack((render, echo + noise + local)), "adaptive")
    assert not stats[:4].any() and not stats[11], stats
    # Weak local speech can create several competing peaks too.
    # Keep the early windows audible when the render isn't periodic.
    windows = [q]
    if tapered:
        tail = slice(q.stop, q.stop + 1600)
        loss = 20 * np.log10(np.linalg.norm(echo[tail]) / max(np.linalg.norm(y[tail]), 1.e-10))
        assert loss > 30, (hop, seed, tail, loss)
    elif width in (9, 17) or seed == 9037:
        windows.append(slice(start, start + 1600))
    if seed == 9037 and hop == 256:
        windows.append(slice(start, start + 800))
    for window in windows:
        sources = np.column_stack((local[window], echo[window]))
        gain, leak = np.linalg.lstsq(sources, y[window], rcond=None)[0]
        error = np.linalg.norm(y[window] - local[window])
        snr = 20 * np.log10(np.linalg.norm(local[window]) / max(error, 1.e-10))
        assert 10**(-3 / 20) <= gain <= 10**(3 / 20), (hop, seed, width, window, gain)
        assert abs(leak) < .3 and snr > -2, (hop, seed, width, window, leak, snr)
    if seed == 9040 and hop == 256:
        # In the same room with no talker, the new prediction used
        # to replace a nearly silent send with an audible echo.
        y, stats = run(hop, np.column_stack((render, echo + noise)), "adaptive")
        assert not stats[:4].any() and not stats[11], stats
        loss = 20 * np.log10(np.linalg.norm(echo[q]) / max(np.linalg.norm(y[q]), 1.e-10))
        assert loss > 30, (hop, seed, q, loss)
    if seed == 9040 and hop == 128:
        # Score the handoff separately. Keeping the temporary path at
        # full weight leaves more error than speech after the attack.
        settled = slice(start + 1600, q.stop)
        assert np.linalg.norm(y[settled] - local[settled]) < np.linalg.norm(local[settled]), (hop, seed)
    kind = "tapered" if tapered else "sustained"
    print(f"adaptive, {hop} frames passed {kind} speech during recovery at seed {seed}, width {width}.")


def check_voiced(hop):
    """Pitch aliases at new syllables must not open the send in a fixed room."""
    n = 16 * 16000

    def resonator(x, frequency, bandwidth):
        w = 2 * np.pi * frequency / 16000
        k = np.arange(800)
        taps = np.exp(-np.pi * bandwidth / 16000)**k * np.sin((k + 1) * w) / np.sin(w)
        return np.convolve(x, taps)[:len(x)]

    # Score the quarter seconds where the false starts occurred. A
    # whole-clip average hides short bursts at syllable boundaries.
    for seed, start in ((4, 213632), (11, 163456), (15, 215296), (24, 120832)):
        rng = np.random.default_rng(seed)
        render = np.zeros(n)
        i = 0
        while i < n - 6000:
            m = int(rng.integers(1600, 5600))
            t = np.arange(m) / 16000
            pitch = rng.uniform(90, 250) * (1 + rng.uniform(-.15, .15) * t / t[-1])
            pulses = np.diff(np.floor(np.cumsum(pitch) / 16000), prepend=0.) + .01 * rng.normal(size=m)
            vowel = np.convolve(pulses, .9**np.arange(80))[:m]
            vowel = resonator(vowel, rng.uniform(280, 800), 90)
            vowel = resonator(vowel, rng.uniform(900, 2200), 120)
            vowel -= vowel.mean()
            envelope = np.sqrt(np.sin(np.pi * (np.arange(m) + .5) / m))
            render[i:i + m] = vowel * (envelope * rng.uniform(.4, 1) / np.std(vowel))
            i += m + int(rng.integers(300, 2500))
        render = .06 * render / np.std(render[:i])
        delay = rng.integers(60, 700)
        taps = rng.normal(size=1120) * np.exp(-np.arange(1120) / rng.uniform(80, 215))
        taps[0] = rng.uniform(.5, .95) * np.linalg.norm(taps)
        echo = np.convolve(render, np.r_[np.zeros(delay), taps])[:n] * .46 / np.linalg.norm(taps)
        y, stats = run(hop, np.column_stack((render, echo + rng.normal(0, .0002, n))), "adaptive")
        assert not stats[:4].any() and not stats[11], stats
        q = slice(start, start + 4000)
        loss = 20 * np.log10(np.linalg.norm(echo[q]) / max(np.linalg.norm(y[q]), 1.e-10))
        assert loss > 30, (hop, seed, q, loss)
    print(f"adaptive, {hop} frames passed stationary voiced playback checks.")


def check_dynamic(hop, seed=6732):
    """Test detector memory and an independent quiet onset exactly at a delay jump."""
    rng = np.random.default_rng(seed)
    n, change = 80000, 49152
    t = np.arange(n) / 16000
    # Changing loudspeaker level excites the detector's memory between hops.
    source = np.convolve(rng.uniform(-.32, .32, n), [.2, .6, .2], "same")
    modulation = .62 + .36 * np.sin(2 * np.pi * (3 * t + .4 * t**2))
    ref = source * modulation
    noise = rng.normal(0, .00033, n)

    # Preserve the random stream for rerunning the same move in longer rooms.
    room_rng = deepcopy(rng)

    def room(delay, gain, decay=215, length=1120, generator=rng):
        h = generator.normal(size=length) * np.exp(-np.arange(length) / decay)
        h[0] = gain * np.linalg.norm(h)

        def apply(x, lag=delay):
            return np.convolve(x, np.r_[np.zeros(lag), h])[:n] * .46 / np.linalg.norm(h)

        return apply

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
    dynamic = room(197, .85)(compressed)
    fixed = room(117, .92)
    other = room(489, -.58)

    def shift(x, start=change):
        return np.r_[fixed(x)[:start], other(x)[start:]]

    shifted = shift(ref)
    voice = np.convolve(rng.normal(size=16000), np.hanning(17), "same")
    q = slice(change, change + len(voice))
    peak = 0.
    for i, v in enumerate(ref):
        peak = max(abs(v), .999 * peak)
        shaped[i] = v / max(1, peak / .10)**.68
    limited = room(231, .7)(shaped)
    # Generate this room last so the existing fixtures keep their exact inputs.
    moved = np.r_[dynamic[:change], room(653, -.65)(compressed)[change:]]

    def check_overlap(scenario, echo, start):
        overlap = slice(start, start + len(voice))
        local = np.zeros(n)
        local[overlap] = .5 * voice * np.std(echo[overlap]) / np.std(voice)
        y = send(echo + noise + local)
        # Score both components on the same samples. A muted voice or dry
        # fallback cannot pass even if the total output level looks plausible.
        for window in (slice(start, start + 1600), overlap):
            sources = np.column_stack((local[window], echo[window]))
            gain, leak = np.linalg.lstsq(sources, y[window], rcond=None)[0]
            snr = ratio(local[window], y[window] - local[window])
            assert 10**(-3 / 20) <= gain <= 10**(3 / 20), (seed, hop, scenario, window, gain)
            if scenario in ("dynamic", "peak"):
                assert abs(leak) < .1 and snr > 10, (seed, hop, window, leak, snr)
            elif scenario == "both":
                max_leak, min_snr = (.20, 0) if window.stop == start + 1600 else (.09, 4)
                assert abs(leak) < max_leak and snr > min_snr, (seed, hop, scenario, window, leak, snr)
            else:
                assert abs(leak) < .3 and snr > -2, (seed, hop, window, leak, snr)
        return local

    def check_restart(playback, mic, fault, channel):
        z = np.column_stack((playback, mic)).astype("<f4")
        z[fault, channel] = np.nan
        y, stats = run(hop, z, "adaptive")
        assert stats[0] == 1 and stats[3] == 2, stats
        clean, _ = run(hop, z[fault + hop:], "adaptive")
        np.testing.assert_array_equal(y[fault + hop:], clean)

    for scenario, echo in [("dynamic", dynamic), ("peak", limited), ("shift", shifted), ("both", moved)]:
        y = send(echo + noise)
        for window in (q, slice(-16000, None)):
            loss = ratio(echo[window], y[window])
            assert loss > 30, (seed, hop, scenario, window, loss)
        local = check_overlap(scenario, echo, change)

    def check_talker(playback, width, start, length, *, level=.5, scale=1., moved_echo=None, fade=False):
        echo = shift(playback, start) if moved_echo is None else moved_echo
        segment = slice(start, start + length)
        weak = np.zeros(n)
        talker = np.convolve(np.random.default_rng(1563).normal(size=length), np.hanning(17), "same")
        weak[segment] = level * talker * np.std(echo[segment]) / np.std(talker)
        if fade:
            # Remove the step without changing the preceding speech level.
            weak[segment.stop - 128:segment.stop] *= np.cos(np.linspace(0, np.pi / 2, 128))**2
        mic = echo + noise + weak
        y, stats = run(hop, scale * np.column_stack((playback, mic)), "adaptive")
        assert not stats[:4].any() and not stats[11], stats
        y = y / scale
        # Score the first 50 ms separately on the original aligned moves.
        # Check the first 100 ms and the entire utterance at every offset.
        # Short interjections are scored only while the talker is active.
        windows = [segment]
        if length > 1600:
            windows.insert(0, slice(start, start + 1600))
        if start == change and length == len(voice) and moved_echo is None:
            windows.insert(0, slice(start, start + 800))
        for window in windows:
            sources = np.column_stack((weak[window], echo[window]))
            gain, leak = np.linalg.lstsq(sources, y[window], rcond=None)[0]
            snr = ratio(weak[window], y[window] - weak[window])
            assert 10**(-3 / 20) <= gain <= 10**(3 / 20), (seed, hop, width, window, gain)
            assert abs(leak) < .3 and snr > -2, (seed, hop, width, window, leak, snr)

        if hop == 256 and start - change in (64, 112):
            # The send still includes these already-cancelled samples.
            prefix = slice(change, start)
            assert ratio(mic[prefix], y[prefix]) > 15, (hop, prefix)
        if width in (9, 17) and start == change and moved_echo is None:
            tail = slice(segment.stop, segment.stop + 1600)
            loss = ratio(echo[tail], y[tail])
            assert loss > 30, (seed, hop, width, tail, loss)
        return mic

    def check_disconnect(playback, mic):
        echo = shift(playback)
        # Disconnect during and after fast adaptation. Check
        # the split suffix alone as well as the original full
        # hop from the cut. Include a non-segment boundary.
        for elapsed in (1024, 4096):
            for offset in (0, hop // 4, 43, hop // 2, 3 * hop // 4):
                cut = change + elapsed + offset
                for digital in (False, True):
                    silent = mic.copy()
                    silent[cut:] = 0 if digital else noise[cut:]
                    y, stats = run(hop, np.column_stack((playback, silent)), "adaptive")
                    assert not stats[:4].any() and not stats[11], stats
                    suffix = slice(cut, cut + hop - offset)
                    for window in (suffix, slice(cut, cut + hop)):
                        loss = ratio(echo[window], y[window])
                        assert loss > 30, (hop, window, digital, loss)
                    if digital:
                        assert not y[suffix].any(), (hop, suffix)

    def check_echo_only(playback, echo, label):
        y, stats = run(hop, np.column_stack((playback, echo + noise)), "adaptive")
        assert not stats[:4].any() and not stats[11], stats
        for window in (slice(change, change + 1600), q):
            loss = ratio(echo[window], y[window])
            assert loss > 30, (seed, hop, label, window, loss)

    # The broadband recovery path can hide a false voice hold during
    # ordinary displacement. Keep noise, room taps and modulation fixed.
    if 6732 <= seed <= 6756:
        filters = [9, 17]
        if seed in (6732, 6748, 6756):
            filters.extend([25, "one-pole"])
        for width in filters:
            filtered = one_pole(source) if width == "one-pole" else np.convolve(source, np.hanning(width), "same")
            filtered *= np.linalg.norm(source) / np.linalg.norm(filtered)
            playback = filtered * modulation

            def check_move(start):
                window = slice(start, start + len(voice))
                echo = shift(playback, start)
                samples = np.column_stack((playback, echo + noise))
                scores = []
                for mode in ("selective", "adaptive"):
                    y, stats = run(hop, samples, mode)
                    assert not stats[:4].any() and not stats[11], stats
                    scores.append(ratio(echo[window], y[window]))
                assert scores[1] > 30 and scores[1] >= scores[0] - .2, (seed, hop, width, start, scores)

            check_move(change)
            if width in (9, 17, 25) and seed == 6732:
                check_move(change + 48)
                mic = check_talker(playback, width, change, len(voice))
                if width in (9, 17):
                    # End at different playback levels, including peaks.
                    for length in (800, 1200, 1600, 2000, 3200, 8000, 12000, 15000):
                        check_talker(playback, width, change, length)
                    # An 8 ms taper leaves no hard edge to trigger release.
                    for length in (1600, 2000, 3200):
                        check_talker(playback, width, change, length, fade=True)
                if width == 17:
                    for offset in range(hop // 16, hop, hop // 16):
                        check_talker(playback, width, change + offset, len(voice))
                    # Interrupt both onset collection and subtraction.
                    for fault in (change + hop, change + 2048):
                        check_restart(playback, mic, fault, 0)

                    # The same input used to flip from muted to clear
                    # under a 0.001% common gain change at hop 256.
                    for scale in (1., .99999, .5):
                        check_talker(playback, width, change, len(voice), level=.345, scale=scale)

                    check_disconnect(playback, mic)

            if width == 17 and seed == 6734:
                # An overly conservative diffuse model silences this talker.
                for offset in (64, 96):
                    check_talker(playback, width, change + offset, len(voice))

            if width == 17 and 6732 <= seed <= 6739:
                # A previously short tail cannot rule out late energy in
                # the new room. Change decay at the move in both directions.
                for old, new in ((215, 600), (600, 215)):
                    generator = deepcopy(room_rng)
                    make_room = partial(room, decay=old, length=1120 if old == 215 else 3120,
                                        generator=generator)
                    make_room(197, .85)
                    before = make_room(117, .92)(playback)
                    after = room(489, -.58, new, 1120 if new == 215 else 3120, generator)(playback)
                    echo = np.r_[before[:change], after[change:]]
                    check_echo_only(playback, echo, ("decay change", old, new))
                    # Pair the same move and noise with an independent
                    # talker. The old tail must not veto the new onset.
                    if (seed == 6732 and new == 600) or (new == 215 and seed in (6732, 6733, 6736, 6738)):
                        check_talker(playback, width, change, len(voice), moved_echo=echo)

            if width == 17 and seed in (6732, 6738):
                for decay, length in ((450, 2340), (600, 3120)):
                    # Reproduce the three room draws above with a longer
                    # tail. The first draw belongs to the compressor case.
                    make_room = partial(room, decay=decay, length=length, generator=deepcopy(room_rng))
                    make_room(197, .85)
                    before = make_room(117, .92)(playback)
                    after = make_room(489, -.58)(playback)
                    check_echo_only(playback, np.r_[before[:change], after[change:]], ("decay", decay))

            if width == 17 and seed in (6732, 6735):
                # Include lags past the predictor and past the render
                # history left at the end of onset collection.
                delays = (1500, 1650, 1800, 1950) if seed == 6732 else (1650, 1950)
                if seed == 6732:
                    # With an aligned move, the 512-sample fit needs all
                    # but its 64 leading taps before the detected lag.
                    # Check the last usable lag, its successor and the
                    # split between current and saved render history.
                    split = 2048 + 2 * hop - 512
                    last = split + 1 - (512 - 64)
                    delays += (last, last + 1, 2048)
                    if split < 2048:
                        delays += (split, split + 1)
                for delay in delays:
                    echo = np.r_[fixed(playback)[:change], other(playback, delay)[change:]]
                    check_echo_only(playback, echo, ("delay", delay))
        if seed == 6732:
            print(f"adaptive, {hop} frames passed low-pass room changes with weak speech at seed {seed}.")

    # Leave time for the recovery mask to engage before a new talker
    # enters. Use the same gain, leakage and SNR bounds at both onsets.
    if seed in (6732, 6734, 6738, 6743):
        for delay in (4000, 12000):
            check_overlap("both", moved, change + delay)
        print(f"adaptive, {hop} frames passed delayed speech during compressed recovery at seed {seed}.")

    # A rejected hop must also clear the running compressor envelopes.
    check_restart(ref, dynamic + noise, change, 1)
    # Interrupt recovery with a bad render. Neither the temporary path nor
    # its overlapping residual may survive the coordinated reset.
    check_restart(ref, moved + noise + local, change + 2048, 0)
    print(f"adaptive, {hop} frames passed compression and simultaneous room and voice changes at seed {seed}.")


def check_diffuse(hop, noise_rms=.00055, seed=451):
    """Interrupt learning in a long room, then add a quiet voice as playback resumes."""
    rng = np.random.default_rng(seed)
    n = 51200
    ref = np.convolve(rng.normal(size=n), np.hanning(5), "same")
    ref *= .055 / np.std(ref)
    ref[8192:16384] = 0
    taps = rng.normal(size=2200) * np.exp(-np.arange(2200) * 4 / 2200)
    taps[0] = -.55 * np.linalg.norm(taps)
    echo = np.convolve(ref, np.r_[np.zeros(531), taps])[:n] * .45 / np.linalg.norm(taps)
    noise = rng.normal(0, noise_rms, n)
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
    assert np.linalg.norm(far) < 10**(-25 / 20) * np.linalg.norm(echo[q]), (seed, hop, noise_rms)
    y = send(echo + noise + local)
    sources = np.column_stack((local[q], echo[q]))
    gain, leak = np.linalg.lstsq(sources, y, rcond=None)[0]
    snr = 20 * np.log10(np.linalg.norm(local[q]) / max(np.linalg.norm(y - local[q]), 1.e-10))
    assert 10**(-3 / 20) <= gain <= 10**(3 / 20), (seed, hop, gain)
    assert abs(leak) < .1 and snr > 3, (seed, hop, leak, snr)
    print(f"adaptive, {hop} frames passed diffuse-room speech and echo checks at {noise_rms} noise RMS, seed {seed}.")


if __name__ == "__main__":
    for size in (128, 256):
        for response in ("protect", "selective", "adaptive"):
            check(size, response)
        for response in ("selective", "adaptive"):
            check_selective(size, response)
        # Keep the original inputs at offset zero. Every draw must pass
        # every bound, including both early and settled scoring windows.
        for offset in range(25):
            check_adaptive(size, 971 + offset)
            check_dynamic(size, 6732 + offset)
            check_diffuse(size, .00055, 451 + offset)
        check_shared_band(size)
        for seed in (5234, 5258):
            check_shared_pitch(size, seed)
        check_handoff(size, 9034)
        check_handoff(size, 9034, 17)
        check_handoff(size, 9037)
        check_handoff(size, 9039)
        check_handoff(size, 9040)
        check_handoff(size, 9041, 9)
        if size == 128:
            check_handoff(size, 69231, 9, tapered=True)
        else:
            check_handoff(size, 69233, 17, tapered=True)
        if size == 256:
            check_handoff(size, 9036)
            check_handoff(size, 9036, 17)
        check_voiced(size)
        # Cuts through ongoing echo and a late mute during established speech.
        for seed in (1375, 1475):
            check_adaptive(size, seed)
        # A quiet, low-frequency onset can have enough energy in the
        # speech band while falling below a wideband level threshold.
        for seed in (6936, 7033):
            check_dynamic(size, seed)
        for rms in (.002, .0032):
            check_diffuse(size, rms)
