#!/usr/bin/env python3
# DMR 4-level (C4FM) demodulator front-end for tr-op25 validation.
#
# Reads an IQ capture, tunes to one DMR channel, FM-demodulates the
# 4800-baud 4-level signal, recovers symbol timing, slices to dibits and
# writes one uint8 (0-3) per symbol — feed the result to dmr_decode.
#
#   dmr_demod.py <iq_file> <offset_hz> <out_dibits> [dur_s] [start_s] [invert]
#
# op25 C4FM dibit mapping: +3 deviation -> 1, +1 -> 0, -1 -> 2, -3 -> 3.
# If no DMR sync locks, re-run with the trailing 'invert' arg = 1.
#
# Part of tr-op25, GPL-3.0-or-later.

import sys
import numpy as np
from scipy import signal

FS = 2.4e6
BAUD = 4800.0
DECIM = 50            # -> 48 kHz, 10 samples/symbol


def main():
    if len(sys.argv) < 4:
        sys.exit("usage: dmr_demod.py <iq_file> <offset_hz> <out_dibits> "
                 "[dur_s] [start_s] [invert]")
    iq_file = sys.argv[1]
    offset = float(sys.argv[2])
    out_file = sys.argv[3]
    dur = float(sys.argv[4]) if len(sys.argv) > 4 else 1e9
    start = float(sys.argv[5]) if len(sys.argv) > 5 else 0.0
    invert = len(sys.argv) > 6 and sys.argv[6] not in ('0', 'no', 'false')

    fsd = FS / DECIM
    cu8 = '.cu8' in iq_file
    if cu8:
        raw = np.memmap(iq_file, dtype=np.uint8, mode='r'); ntot = len(raw) // 2
    else:
        raw = np.memmap(iq_file, dtype=np.complex64, mode='r'); ntot = len(raw)
    s0 = int(start * FS)
    nsamp = min(ntot - s0, int(dur * FS))
    nsamp -= nsamp % (DECIM * 4000)

    # channel low-pass (~6.5 kHz — DMR C4FM in a 12.5 kHz channel)
    taps = signal.firwin(301, 6500.0 / (FS / 2))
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

    # FM discriminator + DC/drift removal
    d = np.angle(base[1:] * np.conj(base[:-1])).astype(np.float64)
    bh, ah = signal.butter(2, 120.0 / (fsd / 2), 'high')
    d = signal.filtfilt(bh, ah, d)
    if invert:
        d = -d

    # baud-rate estimate from the transition clock line
    tr = np.abs(np.diff(d))
    tr -= tr.mean()
    spec = np.abs(np.fft.rfft(tr))
    fr = np.fft.rfftfreq(len(tr), 1.0 / fsd)
    band = (fr > BAUD - 30) & (fr < BAUD + 30)
    pk = np.where(band)[0][np.argmax(spec[band])]
    a_, b_, c_ = spec[pk - 1], spec[pk], spec[pk + 1]
    delta = 0.5 * (a_ - c_) / (a_ - 2 * b_ + c_ + 1e-12)
    rate = fr[pk] + delta * (fr[1] - fr[0])
    period = fsd / rate

    # symbol-centre phase: maximise eye opening
    best = None
    for frac in np.arange(0.0, 1.0, 0.05):
        t = np.arange(period * (2 + frac), len(d) - 2, period)
        ti = t.astype(np.int64)
        mu = t - ti
        sym = d[ti] * (1 - mu) + d[ti + 1] * mu
        sc = np.mean(np.abs(sym - np.median(sym)))
        if best is None or sc > best[0]:
            best = (sc, frac, sym)
    score, frac, sym = best

    # 4-level slice -> dibit
    sym = sym - np.median(sym)
    lo, hi = np.percentile(sym, [12.5, 87.5])    # -3 and +3 level centres
    scale = (hi - lo) / 6.0                       # one deviation unit
    norm = sym / (scale + 1e-12)
    dibit = np.where(norm > 2.0, 1,
            np.where(norm > 0.0, 0,
            np.where(norm > -2.0, 2, 3))).astype(np.uint8)
    dibit.tofile(out_file)

    lv = [float(np.mean(norm[dibit == dv])) if np.any(dibit == dv) else 0.0
          for dv in (1, 0, 2, 3)]
    cnt = np.bincount(dibit, minlength=4)
    print('offset=%+.1fkHz  baud=%.2fHz  phase=%.2f  nsym=%d  eye=%.3f%s'
          % (offset / 1e3, rate, frac, len(dibit), score, '  [inv]' if invert else ''))
    print('  level centres (want ~ +3/+1/-1/-3): %+.2f %+.2f %+.2f %+.2f'
          % (lv[0], lv[1], lv[2], lv[3]))
    print('  dibit counts 0/1/2/3: %d %d %d %d' % (cnt[0], cnt[1], cnt[2], cnt[3]))


if __name__ == '__main__':
    main()
