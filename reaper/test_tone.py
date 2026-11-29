# SPDX-License-Identifier: GPL-3.0-only
# For the Lofi Suite's build (.github/workflows/lofi.yml):
#   test_tone.py OUT.wav                 a 4 s 1 kHz tone, 24-bit stereo at 48 kHz (the program must resample it)
#   test_tone.py --check OUT.wav LO HI   the result: 32-bit float stereo at 44.1 kHz, sound in it, no clipping, and
#                                        the tone's pitch scaled by LO..HI (the tape's speed: SLOW 0.84, SLOWER 0.68)
import struct, sys
import numpy as np

if sys.argv[1] != "--check":
    sr, t = 48000, np.arange(4 * 48000) / 48000
    x = (0.25 * np.sin(2 * np.pi * 1000 * t) * 8388607).astype("<i4")
    st = np.repeat(x, 2)
    data = b"".join(int(v).to_bytes(4, "little", signed=True)[:3] for v in st)
    with open(sys.argv[1], "wb") as f:
        f.write(b"RIFF" + struct.pack("<I", 36 + len(data)) + b"WAVEfmt " + struct.pack("<IHHIIHH", 16, 1, 2, sr, sr * 6, 6, 24))
        f.write(b"data" + struct.pack("<I", len(data)) + data)
    sys.exit(0)

path, lo, hi = sys.argv[2], float(sys.argv[3]), float(sys.argv[4])
b = open(path, "rb").read()
fmt, ch, sr = struct.unpack("<HHI", b[20:28])
assert (fmt, ch, sr) == (3, 2, 44100), (fmt, ch, sr)
x = np.frombuffer(b[44:], "<f4").reshape(-1, 2)[:, 0]
mid = x[len(x) // 4: 3 * len(x) // 4]
peak, rms = np.abs(x).max(), np.sqrt(np.mean(mid ** 2))
spec = np.abs(np.fft.rfft(mid * np.hanning(len(mid))))
f0 = np.argmax(spec) * 44100 / len(mid)
print(f"{path}: {len(x) / 44100:.2f} s, peak {peak:.3f}, rms {rms:.3f}, tone {f0:.0f} Hz (x{f0 / 1000:.3f})")
assert rms > 0.02 and peak < 1.0, "silent or clipped"
assert lo <= f0 / 1000 <= hi, "the tape's speed is off"
