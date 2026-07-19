#!/usr/bin/env python3
# Analog FM voice extractor — pulls listenable audio out of an EDACS
# analog voice channel in an IQ capture and writes a squelched 8 kHz WAV,
# so a capture can be sanity-checked by ear. (Digital channels — ProVoice
# / data — come out as a harsh buzz, which itself identifies them.)
#
#   fm_audio.py <iq_file> <offset_hz> <out_wav> [dur_s] [start_s]
#
# Part of tr-op25, GPL-3.0-or-later.

import sys
import numpy as np
from scipy import signal
from scipy.io import wavfile

FS = 2.4e6
DECIM = 50            # 2.4 Msps -> 48 kHz before the discriminator
AUDIO_DECIM = 6       # 48 kHz -> 8 kHz audio out


def main():
    if len(sys.argv) < 4:
        sys.exit("usage: fm_audio.py <iq_file> <offset_hz> <out_wav> [dur_s] [start_s]")
    iq = sys.argv[1]
    offset = float(sys.argv[2])
    out = sys.argv[3]
    dur = float(sys.argv[4]) if len(sys.argv) > 4 else 1e9
    start = float(sys.argv[5]) if len(sys.argv) > 5 else 0.0

    cu8 = '.cu8' in iq
    if cu8:
        raw = np.memmap(iq, dtype=np.uint8, mode='r'); ntot = len(raw) // 2
    else:
        raw = np.memmap(iq, dtype=np.complex64, mode='r'); ntot = len(raw)
    s0 = int(start * FS)
    nsamp = min(ntot - s0, int(dur * FS))
    nsamp -= nsamp % (DECIM * 8000)

    # mix the channel to baseband, low-pass (~8 kHz), decimate to 48 kHz
    taps = signal.firwin(301, 8000.0 / (FS / 2))
    zi = np.zeros(len(taps) - 1)
    base = []
    ph = 0.0
    dph = -2.0 * np.pi * offset / FS
    chunk = DECIM * 48000
    for c0 in range(0, nsamp, chunk):
        a, b = s0 + c0, s0 + c0 + chunk
        if cu8:
            u = np.asarray(raw[2 * a:2 * b], dtype=np.float32)
            x = ((u[0::2] - 127.5) + 1j * (u[1::2] - 127.5)).astype(np.complex64)
        else:
            x = np.asarray(raw[a:b], dtype=np.complex64)
        n = np.arange(len(x))
        x = x * np.exp(1j * (ph + dph * n)).astype(np.complex64)
        ph = (ph + dph * len(x)) % (2.0 * np.pi)
        y, zi = signal.lfilter(taps, 1.0, x, zi=zi)
        base.append(y[::DECIM].astype(np.complex64))
    base = np.concatenate(base)
    fsd = FS / DECIM                                  # 48000

    # FM discriminator
    audio = np.angle(base[1:] * np.conj(base[:-1])).astype(np.float64)

    # carrier-power squelch: mute when no signal is present
    rssi = np.abs(base[1:])
    k = max(1, int(fsd * 0.02))
    env = signal.lfilter(np.ones(k) / k, 1.0, rssi)
    floor = np.percentile(env, 20)
    peak = np.percentile(env, 99)
    gate = env > floor + 0.30 * (peak - floor)
    audio[~gate] = 0.0

    # voice band-pass 300-3400 Hz, then downsample to 8 kHz
    bp = signal.firwin(255, [300.0 / (fsd / 2), 3400.0 / (fsd / 2)], pass_zero=False)
    audio = signal.lfilter(bp, 1.0, audio)
    audio = audio[::AUDIO_DECIM]
    fa = int(fsd / AUDIO_DECIM)                       # 8000

    m = max(np.max(np.abs(audio)), 1e-3)
    pcm = np.int16(np.clip(audio / m, -1.0, 1.0) * 28000)
    wavfile.write(out, fa, pcm)

    print('offset=%+.1fkHz  wrote %s  %.1fs @ %dHz  un-squelched=%.1f%%'
          % (offset / 1e3, out, len(pcm) / fa, fa, gate.mean() * 100))


if __name__ == '__main__':
    main()
