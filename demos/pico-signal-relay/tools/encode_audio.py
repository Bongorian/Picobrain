"""Encode a 40-second soundtrack and its display levels for the Pico's uPD7759."""
import argparse
from math import gcd, sqrt
from pathlib import Path
import re
import wave
import numpy as np
from scipy.signal import butter, resample_poly, sosfilt

SAMPLE_RATE = 10_000
SECONDS = 40
BLOCK = 256
LEVEL_HZ = 20


def samples(wav):
    with wave.open(str(wav), "rb") as audio:
        if audio.getsampwidth() != 2:
            raise ValueError("Expected a PCM16 WAV")
        pcm = np.frombuffer(audio.readframes(audio.getnframes()), dtype="<i2")
        mono = pcm.reshape(-1, audio.getnchannels()).mean(axis=1)
        rate = audio.getframerate()
    divisor = gcd(rate, SAMPLE_RATE)
    pcm = resample_poly(mono, SAMPLE_RATE//divisor, rate//divisor)
    pcm = sosfilt(butter(3, (65, 4250), "bandpass", fs=SAMPLE_RATE, output="sos"), pcm)
    count = SAMPLE_RATE * SECONDS
    peak = np.abs(pcm).max(initial=0)
    if len(pcm) != count or peak == 0:
        raise ValueError("Expected a nonempty 40-second soundtrack")
    scale = 455 / peak
    fade = SAMPLE_RATE // 20
    return [round(value*scale*min(1, n/fade, (count-1-n)/fade))
            for n, value in enumerate(pcm)]


def table(source, name, size):
    body = source.split(name + "[", 1)[1].split("=", 1)[1].split(";", 1)[0]
    values = list(map(int, re.findall(r"-?\d+", body)))
    if len(values) != size:
        raise ValueError(f"Unexpected ADPCM decoder table: {name}")
    return values


def encode(pcm, decoder):
    delta = table(decoder, "step_deltas", 256)
    jumps = table(decoder, "state_deltas", 16)
    steps = [delta[i:i+16] for i in range(0, len(delta), 16)]
    codes = bytearray([0])
    state = previous = 0
    rate = 320_000 // SAMPLE_RATE - 1
    for offset in range(0, len(pcm), BLOCK):
        block = pcm[offset:offset+BLOCK]
        if len(block) % 2:
            raise ValueError("Expected pairs of output samples")
        if len(block) == BLOCK:
            codes.append(0x40 | rate)
        else:
            codes.extend((0x80 | rate, len(block)-1))
        for i, value in enumerate(block):
            choices = steps[state]
            error = value - previous
            code = min(range(16), key=lambda n: abs(error-choices[n]))
            previous += choices[code]
            state = max(0, min(15, state+jumps[code]))
            if i % 2:
                codes[-1] |= code
            else:
                codes.append(code << 4)
    codes.append(0)
    if len(codes) % 2:
        codes.append(0)
    return codes


def meter(pcm):
    size = SAMPLE_RATE // LEVEL_HZ
    readings = []
    low = mid = high = 0.0
    for offset in range(0, len(pcm), size):
        energy = [0.0]*4
        for value in pcm[offset:offset+size]:
            low += 0.06*(value-low)
            mid += 0.29*(value-mid)
            high += 0.7*(value-high)
            for band, sample in enumerate((low, mid-low, high-mid, value-high)):
                energy[band] += sample*sample
        readings.extend(min(63, round(sqrt(value/size)*gain))
                        for value, gain in zip(energy, (0.6, 0.8, 1.7, 2.7)))
    return readings


def c_array(values, width):
    return "\n".join("    " + ", ".join(f"0x{x:02x}" for x in values[i:i+width]) + ","
                     for i in range(0, len(values), width))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("wav", type=Path)
    parser.add_argument("decoder", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    pcm = samples(args.wav)
    levels = meter(pcm)
    stream = encode(pcm, args.decoder.read_text())
    args.output.write_text(
        f"enum {{ MUSIC_SECONDS = {SECONDS}, METER_HZ = {LEVEL_HZ} }};\n"
        "static const u8 soundtrack[] = {\n" + c_array(stream, 16) + "\n};\n"
        "static const u8 meters[] = {\n" + c_array(levels, 16) + "\n};\n")


if __name__ == "__main__":
    main()
