"""Optional recorded compression and room-change control. See README.md for inputs."""

import hashlib
import sys
from pathlib import Path

import numpy as np

from check import run


def clip(path, digest):
    raw = Path(path).read_bytes()
    if hashlib.sha256(raw).hexdigest() != digest:
        raise ValueError(f"{path} differs from the audited recording")
    return normalize(np.frombuffer(raw, "<f4")[:192000].astype(float), .06)


def rms(x):
    return np.sqrt(np.mean(x * x))


def normalize(x, level):
    return x * level / rms(x)


def check_pair(far, near, seed, hop, *, check_silence=False):
    n, change = 96000, 57600
    active = slice(change, change + 24000)
    onset = slice(change, change + 1600)
    playback = normalize(np.roll(far, -64882)[:n], .061)
    voice = np.roll(near, -48157)[:n].copy()
    voice[:change] = 0

    rng = np.random.default_rng(seed)
    noise = rng.normal(0, .0005, n)
    compressed = np.empty(n)
    power = 0.
    for i, sample in enumerate(playback):
        power += (.021 if sample**2 > power else .0008) * (sample**2 - power)
        compressed[i] = sample / max(1, power / .003)**.29

    def room(length, decay, gain, delay):
        taps = rng.normal(size=length) * np.exp(-np.arange(length) / decay)
        taps[0] = gain * np.linalg.norm(taps)
        return normalize(np.convolve(compressed, np.r_[np.zeros(delay), taps])[:n], .024)

    echo = room(1300, 240, 1.1, 289)
    echo[change:] = room(1580, 314, -.84, 751)[change:]
    voice *= .5 * rms(echo[active]) / rms(voice[active])

    # Keep the echo-only input identical to the paired double-talk run.
    def send(local):
        y, stats = run(hop, np.column_stack((playback, echo + noise + local)), "adaptive")
        assert not stats[:4].any() and not stats[11], stats
        return y

    print(f"Recorded pair at seed {seed}, hop {hop}")
    if check_silence:
        quiet = send(0.)
        loss = 20 * np.log10(rms(echo[onset]) / max(rms(quiet[onset]), 1.e-10))
        assert loss > 30, loss
        print(f"Echo-only first 100 ms, {loss:.2f} dB attenuation")
    y = send(voice)
    for window in (onset, active):
        sources = np.column_stack((voice[window], echo[window]))
        gain, leak = np.linalg.lstsq(sources, y[window], rcond=None)[0]
        snr = 20 * np.log10(rms(voice[window]) / max(rms(y[window] - voice[window]), 1.e-10))
        assert 10**(-3 / 20) <= gain <= 10**(3 / 20), (window, gain)
        assert abs(leak) < .3 and snr > -2, (window, leak, snr)
        print(f"Double talk {(window.stop - change) // 16} ms, gain {gain:.3f}, echo {leak:.3f}, SNR {snr:.2f} dB")


if __name__ == "__main__":
    if len(sys.argv) not in (4, 5):
        sys.exit("Usage: check_recorded.py ECHO_EVAL FAR_F32LE NEAR_F32LE [ALTERNATE_FAR_F32LE]")
    far = clip(sys.argv[2], "9da81bd48ff235949eed377763cebf2a5a84ad241da5a3eec9a5942259156fec")
    near = clip(sys.argv[3], "bea438a0ea1ace0b428b33c7c30a07b4f2a51c30d797ebdf29de7c1f34c22b5f")
    check_pair(far, near, 64407, 128, check_silence=True)
    if len(sys.argv) == 5:
        # A dip in the local voice must not hand back to a louder
        # echo during fast adaptation. The first speaker is now local.
        alternate = clip(sys.argv[4], "de01f5eee07b134e7c760f79f076f20eeecd90c0c62cd9c82057f4aeafd7c923")
        for size in (128, 256):
            check_pair(alternate, far, 64584, size)
