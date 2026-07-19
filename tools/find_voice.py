#!/usr/bin/env python3
# Scan the in-band EDACS voice channels of a capture for voice bursts and
# classify each burst digital (9600-baud GFSK — ProVoice candidate) vs
# analog FM, from the signal itself — independent of the control channel.
#
#   find_voice.py <iq_file>
#
# Part of tr-op25, GPL-3.0-or-later.

import sys
import numpy as np
from scipy import signal

FS = 2.4e6
CENTER = 857.2e6
# in-band Mt Beacon voice channels (LCN03 is the control channel — skipped)
CH = {1: 856.1875e6, 2: 857.1875e6, 5: 856.6875e6, 7: 858.1875e6}


def main():
    fn = sys.argv[1]
    cu8 = '.cu8' in fn
    if cu8:
        raw = np.memmap(fn, dtype=np.uint8, mode='r')
        ntot = len(raw) // 2
    else:
        raw = np.memmap(fn, dtype=np.complex64, mode='r')
        ntot = len(raw)

    def getiq(a, b):
        if cu8:
            u = np.asarray(raw[2 * a:2 * b], dtype=np.float32)
            return ((u[0::2] - 127.5) + 1j * (u[1::2] - 127.5)).astype(np.complex64)
        return np.asarray(raw[a:b], dtype=np.complex64)

    print('%.0f s capture, scanning %d in-band voice channels' % (ntot / FS, len(CH)))

    # --- power envelope per channel over time -------------------------------
    N = 32768
    step = 3 * N
    nwin = (ntot - N) // step
    tw = np.zeros(nwin)
    P = {k: np.zeros(nwin) for k in CH}
    fr = np.fft.fftshift(np.fft.fftfreq(N, 1 / FS))
    for w in range(nwin):
        s = w * step
        x = getiq(s, s + N)
        psd = np.abs(np.fft.fftshift(np.fft.fft(x))) ** 2
        tw[w] = s / FS
        for k, f in CH.items():
            b = (fr > f - CENTER - 10e3) & (fr < f - CENTER + 10e3)
            P[k][w] = 10 * np.log10(psd[b].mean() + 1e-12)

    # --- classify a 2 s window: 9600-baud clock-line strength ---------------
    taps = signal.firwin(301, 13000.0 / (FS / 2))

    def clk_strength(off, t0):
        s = int(max(0, t0) * FS)
        n = int(min(2.0 * FS, ntot - s))
        x = getiq(s, s + n) * np.exp(-2j * np.pi * off / FS * np.arange(n)).astype(np.complex64)
        x = signal.lfilter(taps, 1.0, x)[::25]
        fsd = FS / 25
        d = np.angle(x[1:] * np.conj(x[:-1])).astype(float)
        d -= d.mean()
        tr = np.abs(np.diff(d))
        tr -= tr.mean()
        sp = np.abs(np.fft.rfft(tr))
        frq = np.fft.rfftfreq(len(tr), 1 / fsd)
        band = (frq > 9300) & (frq < 9900)
        floor = np.median(sp[(frq > 6000) & (frq < 9000)])
        return sp[band].max() / (floor + 1e-9)

    # --- per channel: find bursts, classify ---------------------------------
    for k in sorted(CH):
        p = P[k]
        thr = np.percentile(p, 30) + 8
        act = p > thr
        runs = []
        i = 0
        while i < len(act):
            if act[i]:
                j = i
                while j < len(act) and act[j]:
                    j += 1
                if tw[min(j, nwin - 1)] - tw[i] >= 1.0:
                    runs.append((tw[i], tw[min(j, nwin - 1)]))
                i = j
            else:
                i += 1
        print('\nLCN%d (%.4f MHz): %d burst(s)' % (k, CH[k] / 1e6, len(runs)))
        for a, b in runs:
            clk = clk_strength(CH[k] - CENTER, (a + b) / 2 - 1.0)
            kind = 'DIGITAL  <-- ProVoice candidate' if clk > 8 else 'analog FM'
            print('  %6.1f - %6.1f s   9600-clk %5.1fx   %s' % (a, b, clk, kind))


if __name__ == '__main__':
    main()
