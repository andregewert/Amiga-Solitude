#!/usr/bin/env python3
"""Synthesises the sound effects of Solitude as IFF 8SVX files (make sounds).

Card noises are mostly filtered noise with a short envelope, so they are
built here instead of recorded: a flick when cards are taken, a snap with
a soft thump when they are put down, a brighter one on a foundation, a
short slide when the stock deals one card, a longer swish when it deals
several or is turned over, a riffle for a new deal and a small chime for
a won game. Everything is mono, 8 bit, 16000 Hz (Paula plays it directly)
and made from a fixed random seed, so the files only change with this
script.

Usage: mksounds.py <dir> [--wav <dir>]
  writes <dir>/<Name>.8svx; --wav also writes WAV files to listen to on the
  host.

Pure Python (no numpy). The names are the ones src/sound.c loads from
PROGDIR:Sounds.
"""
import math
import os
import random
import struct
import sys
import wave

RATE = 16000


def silence(seconds):
    """A list of zero samples."""
    return [0.0] * int(seconds * RATE)


def mix(a, b, at=0.0, gain=1.0):
    """Add b into a, starting at second at (a grows as needed)."""
    start = int(at * RATE)
    if len(a) < start + len(b):
        a.extend([0.0] * (start + len(b) - len(a)))
    for i, v in enumerate(b):
        a[start + i] += v * gain
    return a


def noise(rng, seconds):
    """White noise in -1..1."""
    return [rng.uniform(-1.0, 1.0) for _ in range(int(seconds * RATE))]


def bandpass(x, low, high):
    """A soft band pass: a one-pole high pass at low, then two one-pole low
    passes at high (enough for noise that is shaped by its envelope)."""
    def lp_coef(f):
        return 1.0 - math.exp(-2.0 * math.pi * f / RATE)
    out = []
    a_hp = math.exp(-2.0 * math.pi * low / RATE)
    a_lp = lp_coef(high)
    prev_x = prev_y = 0.0
    l1 = l2 = 0.0
    for v in x:
        hp = a_hp * (prev_y + v - prev_x)
        prev_x, prev_y = v, hp
        l1 += a_lp * (hp - l1)
        l2 += a_lp * (l1 - l2)
        out.append(l2)
    return out


def envelope(x, attack, decay):
    """Linear attack (seconds), then exponential decay (time constant)."""
    n_att = max(1, int(attack * RATE))
    out = []
    for i, v in enumerate(x):
        if i < n_att:
            g = i / n_att
        else:
            g = math.exp(-(i - n_att) / (decay * RATE))
        out.append(v * g)
    return out


def swell(x, peak):
    """Rise to the full level at the fraction peak of the length, then fall
    (a sine-shaped hump, for slides)."""
    n = len(x)
    out = []
    for i, v in enumerate(x):
        t = i / n
        g = math.sin(math.pi * 0.5 * t / peak) if t < peak else math.cos(math.pi * 0.5 * (t - peak) / (1 - peak))
        out.append(v * g * g)
    return out


def tone(freq, seconds, decay, harmonics=((1, 1.0),)):
    """A decaying tone of a few harmonics (bell-like with high partials)."""
    n = int(seconds * RATE)
    out = []
    for i in range(n):
        t = i / RATE
        v = sum(a * math.sin(2 * math.pi * freq * h * t) * math.exp(-t * h / decay) for h, a in harmonics)
        out.append(v * min(1.0, i / (0.002 * RATE)))
    return out


def thump(freq, seconds, decay):
    """A low knock: a sine falling in pitch."""
    n = int(seconds * RATE)
    out, phase = [], 0.0
    for i in range(n):
        t = i / RATE
        phase += 2 * math.pi * freq * (1.0 - 0.4 * min(1.0, t / seconds)) / RATE
        out.append(math.sin(phase) * math.exp(-t / decay))
    return out


def pick(rng):
    """Cards taken up: a short high flick."""
    return envelope(bandpass(noise(rng, 0.06), 2500, 6000), 0.002, 0.012)


def place(rng):
    """Cards put down: a light snap with a faint knock below (kept soft,
    it is heard on nearly every move)."""
    s = envelope(bandpass(noise(rng, 0.07), 1500, 5500), 0.001, 0.010)
    return mix(s, thump(220, 0.05, 0.012), gain=0.25)


def foundation(rng):
    """A card on a foundation: a little brighter than place."""
    s = envelope(bandpass(noise(rng, 0.07), 2200, 7000), 0.001, 0.011)
    mix(s, thump(380, 0.05, 0.012), gain=0.2)
    return mix(s, envelope(bandpass(noise(rng, 0.03), 3000, 7500), 0.0005, 0.004), at=0.010, gain=0.35)


def deal(rng):
    """One card slid off the stock: a single short slide."""
    return swell(bandpass(noise(rng, 0.09), 1500, 5500), 0.3)


def deal_many(rng):
    """Several cards dealt at once, or the waste turned over: a longer
    swish that rises and falls, then a snap."""
    s = swell(bandpass(noise(rng, 0.15), 1200, 5000), 0.35)
    return mix(s, envelope(bandpass(noise(rng, 0.05), 900, 4000), 0.001, 0.012), at=0.11, gain=0.7)


def shuffle(rng):
    """A riffle: some thirty clicks, faster in the middle, then the cards
    pushed together."""
    out = silence(0.05)
    t, n = 0.02, 32
    for i in range(n):
        # gap shrinks towards the middle of the riffle and grows again
        x = i / (n - 1)
        gap = 0.024 - 0.014 * math.sin(math.pi * x)
        click = envelope(bandpass(noise(rng, 0.02), 1500 + rng.uniform(-300, 300), 6000), 0.0005,
                         0.0035 + rng.uniform(0, 0.002))
        mix(out, click, at=t, gain=rng.uniform(0.55, 1.0))
        t += gap * rng.uniform(0.8, 1.2)
    push = swell(bandpass(noise(rng, 0.16), 600, 3500), 0.6)
    mix(out, push, at=t + 0.03, gain=0.8)
    return mix(out, thump(140, 0.08, 0.02), at=t + 0.17, gain=0.5)


def win(rng):
    """A won game: a short arpeggio of bell-like tones (C, E, G, C)."""
    bell = ((1, 1.0), (2, 0.35), (3, 0.12), (4.2, 0.06))
    out = silence(0.0)
    for k, f in enumerate((523.25, 659.25, 783.99, 1046.5)):
        mix(out, tone(f, 0.9 - 0.1 * k, 0.22 + 0.06 * k, bell), at=0.09 * k, gain=0.7)
    return out


#: name, function, peak level (0-1, the frequent sounds stay quieter) and
#: random seed (fixed per sound, so one can change without the others)
SOUNDS = (("Pick", pick, 0.6, 1000), ("Place", place, 0.5, 1001), ("Foundation", foundation, 0.55, 1002),
          ("Deal", deal, 0.7, 1006), ("DealMany", deal_many, 0.8, 1003), ("Shuffle", shuffle, 0.85, 1004),
          ("Win", win, 0.85, 1005))


def to_bytes(x, peak=0.85):
    """Normalise to the peak and convert to signed 8 bit, with a short fade
    at the end so the last sample is 0 (no click when Paula stops)."""
    m = max(abs(v) for v in x) or 1.0
    n = len(x)
    fade = min(n, int(0.004 * RATE))
    out = bytearray()
    for i, v in enumerate(x):
        g = (n - 1 - i) / fade if i >= n - fade else 1.0
        out.append(max(-128, min(127, int(round(v / m * peak * 127 * g)))) & 0xff)
    if len(out) & 1:            # audio.device wants an even length
        out.append(0)
    return bytes(out)


def chunk(cid, data):
    """An IFF chunk, padded to an even length."""
    pad = b"\0" if len(data) & 1 else b""
    return cid + struct.pack(">I", len(data)) + data + pad


def write_8svx(path, name, body):
    """Write a one-shot 8SVX file (VHDR, NAME, BODY, uncompressed)."""
    vhdr = struct.pack(">IIIHBBI", len(body), 0, 0, RATE, 1, 0, 0x10000)
    data = b"8SVX" + chunk(b"VHDR", vhdr) + chunk(b"NAME", name.encode("ascii")) + chunk(b"BODY", body)
    with open(path, "wb") as f:
        f.write(b"FORM" + struct.pack(">I", len(data)) + data)


def write_wav(path, body):
    """Write the samples as an 8-bit WAV (unsigned) to listen to."""
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(1)
        w.setframerate(RATE)
        w.writeframes(bytes((b + 128) & 0xff for b in body))


def main():
    args = sys.argv[1:]
    wavdir = None
    if "--wav" in args:
        i = args.index("--wav")
        wavdir = args[i + 1]
        del args[i:i + 2]
    if len(args) != 1:
        sys.exit(__doc__)
    os.makedirs(args[0], exist_ok=True)
    if wavdir:
        os.makedirs(wavdir, exist_ok=True)
    for name, make, peak, seed in SOUNDS:
        body = to_bytes(make(random.Random(seed)), peak)
        write_8svx(os.path.join(args[0], name + ".8svx"), name, body)
        if wavdir:
            write_wav(os.path.join(wavdir, name + ".wav"), body)
        print("%-11s %6d bytes, %.2f s" % (name, len(body), len(body) / RATE))


if __name__ == "__main__":
    main()
