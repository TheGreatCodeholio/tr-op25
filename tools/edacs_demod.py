#!/usr/bin/env python3
# EDACS / ProVoice demodulator front-end for tr-op25 validation.
#
# Reads a gqrx complex-float32 IQ capture, tunes to one channel, FM-
# demodulates the 9600-baud GFSK, recovers symbol timing, and writes a
# hard-decision bit stream (one uint8 0/1 per symbol) that can be fed to
# the rx_edacs / rx_provoice decoders.
#
#   edacs_demod.py <iq_file> <offset_hz> <out_bits> [duration_s]
#
# Part of tr-op25, GPL-3.0-or-later.

import sys
import numpy as np
from scipy import signal

FS = 2.4e6          # capture sample rate
BAUD = 9600.0
DECIM = 25          # -> 96 kHz, 10 samples/symbol


def main():
    if len(sys.argv) < 4:
        sys.exit("usage: edacs_demod.py <iq_file> <offset_hz> <out_bits> [dur_s] [start_s]")
    iq_file = sys.argv[1]
    offset = float(sys.argv[2])
    out_file = sys.argv[3]
    dur = float(sys.argv[4]) if len(sys.argv) > 4 else 1e9
    start = float(sys.argv[5]) if len(sys.argv) > 5 else 0.0

    fsd = FS / DECIM
    # gqrx writes float32 complex ('_fc.raw'); rtl_sdr writes uint8 I/Q
    # ('.cu8'). Pick the reader from the filename.
    cu8 = '.cu8' in iq_file
    if cu8:
        raw = np.memmap(iq_file, dtype=np.uint8, mode='r')
        ntotal = len(raw) // 2
    else:
        raw = np.memmap(iq_file, dtype=np.complex64, mode='r')
        ntotal = len(raw)
    s0 = int(start * FS)
    nsamp = min(ntotal - s0, int(dur * FS))
    nsamp -= nsamp % (DECIM * 4000)

    # channel low-pass (~13 kHz), applied as we mix down and decimate
    taps = signal.firwin(301, 13000.0 / (FS / 2))
    zi = np.zeros(len(taps) - 1)

    base = []
    ph = 0.0
    dph = -2.0 * np.pi * offset / FS
    chunk = DECIM * 96000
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

    # FM discriminator
    d = np.angle(base[1:] * np.conj(base[:-1])).astype(np.float64)
    # remove DC / slow drift (zero-phase high-pass, well below the baud rate)
    bh, ah = signal.butter(2, 120.0 / (fsd / 2), 'high')
    d = signal.filtfilt(bh, ah, d)

    # precise baud-rate estimate from the transition-energy clock line
    tr = np.abs(np.diff(d))
    tr = tr - tr.mean()
    spec = np.abs(np.fft.rfft(tr))
    freqs = np.fft.rfftfreq(len(tr), 1.0 / fsd)
    bandsel = (freqs > BAUD - 40) & (freqs < BAUD + 40)
    peak = np.where(bandsel)[0][np.argmax(spec[bandsel])]
    # quadratic interpolation around the peak bin
    a, b, c = spec[peak - 1], spec[peak], spec[peak + 1]
    delta = 0.5 * (a - c) / (a - 2 * b + c + 1e-12)
    rate = freqs[peak] + delta * (freqs[1] - freqs[0])
    period = fsd / rate

    # choose the symbol-centre phase that maximises eye opening
    nidx = np.arange(len(d))
    best = None
    for frac in np.arange(0.0, 1.0, 0.05):
        t = np.arange(period * (2 + frac), len(d) - 2, period)
        ti = t.astype(np.int64)
        mu = t - ti
        sym = d[ti] * (1 - mu) + d[ti + 1] * mu
        score = np.mean(np.abs(sym - np.median(sym)))
        if best is None or score > best[0]:
            best = (score, frac, sym)
    score, frac, sym = best

    sym = sym - np.median(sym)
    bits = (sym > 0).astype(np.uint8)
    bits.tofile(out_file)

    # diagnostics
    pos = sym[sym > 0]
    neg = sym[sym < 0]
    print(f"offset={offset/1e3:+.1f}kHz  baud={rate:.2f}Hz  phase={frac:.2f}  "
          f"nsym={len(bits)}  eye={score:.3f}")
    print(f"  level split: +{pos.mean():.3f} ({len(pos)})  "
          f"{neg.mean():.3f} ({len(neg)})  ones={bits.mean()*100:.1f}%")


if __name__ == '__main__':
    main()
