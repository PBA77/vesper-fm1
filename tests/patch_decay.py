#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Check factory mallet articulation with the Vesper host renderer."""

import argparse
import math
import subprocess
import sys
import tempfile
import wave
from array import array
from pathlib import Path


def render(host, directory, program, notes, end_ms):
    prefix = directory / f"patch-{program}"
    script = prefix.with_suffix(".txt")
    # Isolate A, use its factory FX, and bypass the master filters.
    controls = ["10 midi 0xb0 34 0", "10 midi 0xb0 35 0", "10 midi 0xb0 36 127",
                "10 midi 0xb0 37 0", "10 midi 0xb0 38 0", f"20 midi 0xc0 {program} 0"]
    script.write_text("\n".join([*controls, *notes, f"{end_ms} end", ""]))
    subprocess.run([str(host), str(prefix), str(script)], stdout=subprocess.DEVNULL, check=True)
    with wave.open(str(prefix.with_suffix(".wav")), "rb") as wav:
        assert (wav.getsampwidth(), wav.getnchannels(), wav.getframerate()) == (2, 2, 44100)
        samples = array("h")
        samples.frombytes(wav.readframes(wav.getnframes()))
    if sys.byteorder != "little":
        samples.byteswap()
    return samples


def rms_db(samples, start_ms, end_ms):
    # Include both channels, preserving stereo energy.
    window = samples[2 * (44100 * start_ms // 1000):2 * (44100 * end_ms // 1000)]
    power = sum(x * x for x in window) / (len(window) * 32768**2)
    return 10 * math.log10(max(power, 1e-16))


def check(host, directory):
    losses = {}
    for program, name, minimum_loss in (
        (17, "Glass Needles", 35), (18, "Salt Chimes", 8),
        (19, "Hollow Marimba", 40), (21, "Amber Mallet", 15),
    ):
        audio = render(host, directory, program, ["300 midi 0x90 60 112", "2300 midi 0x80 60 0"], 2600)
        onset = rms_db(audio, 350, 550)
        assert onset > -45, f"{name} onset too quiet: {onset:.1f} dBFS"
        loss = onset - rms_db(audio, 1800, 2300)
        print(f"{name}: held-note decay {loss:.1f} dB")
        assert loss >= minimum_loss, f"{name} needs at least {minimum_loss} dB decay"
        losses[program] = loss
    assert losses[19] > losses[21] + 12, "wooden marimba should decay faster than the softer mallet"
    assert losses[17] > losses[18] + 10, "glass pluck should decay faster than the chimes"

    # Keep the lower key held across two strikes of the upper key.
    audio = render(host, directory, 19, ["300 midi 0x90 48 112", "1500 midi 0x90 60 112",
                                        "1750 midi 0x80 60 0", "2450 midi 0x90 60 112",
                                        "2700 midi 0x80 60 0", "2850 midi 0x80 48 0"], 3000)
    for start in (1500, 2450):
        before = rms_db(audio, start - 120, start - 20)
        hit = rms_db(audio, start + 20, start + 140)
        assert hit > -40 and hit > before + 15, f"missing marimba attack at {start} ms"


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("host", type=Path, help="compiled Vesper host renderer")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as scratch:
        check(args.host.resolve(), Path(scratch))
