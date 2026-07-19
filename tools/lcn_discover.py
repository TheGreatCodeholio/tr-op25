#!/usr/bin/env python3
# EDACS LCN discovery.
#
# The EDACS control channel transmits a Logical Channel Number (LCN) but
# never the RF frequency. This recovers the LCN->frequency map from a
# wideband capture by correlation:
#
#   * build a spectrogram of the captured band and find active channels;
#   * for every LCN, take the times the control channel granted it;
#   * a channel's LCN is the one whose grants nearly all fall inside that
#     channel's on-air bursts  (score = grants-in-bursts / total-grants).
#
#   lcn_discover.py <iq_file> <edacs_decode_output.txt> [baud]
#
# Part of tr-op25, GPL-3.0-or-later.

import sys
import numpy as np
from collections import defaultdict
from scipy.signal import find_peaks

FS = 2.4e6
CENTER = 857.2e6
GRANT_MT1 = {1, 2, 3, 6}          # TDMA / data / digital-voice / analog-voice
RR = {1: 856.1875e6, 2: 857.1875e6, 3: 857.7125e6, 4: 854.1375e6,
      5: 856.6875e6, 6: 859.6125e6, 7: 858.1875e6, 8: 859.1875e6,
      9: 860.1875e6}


def main():
    iq, txt = sys.argv[1], sys.argv[2]
    baud = float(sys.argv[3]) if len(sys.argv) > 3 else 9599.81

    # --- grants from the decoded control channel: (lcn, time_s) ------------
    grants = []
    for ln in open(txt):
        p = ln.split()
        if len(p) >= 3 and p[0] == 'msg' and p[2].startswith('@'):
            m = int(p[1], 16)
            if ((m >> 23) & 0x1F) in GRANT_MT1:
                grants.append(((m >> 17) & 0x1F, int(p[2][1:]) / baud))
    print('%d voice/data grants parsed from control channel' % len(grants))

    # --- spectrogram of the captured band ----------------------------------
    cu8 = '.cu8' in iq
    if cu8:
        rawm = np.memmap(iq, dtype=np.uint8, mode='r'); ntot = len(rawm) // 2
    else:
        rawm = np.memmap(iq, dtype=np.complex64, mode='r'); ntot = len(rawm)

    def getiq(a, b):
        if cu8:
            u = np.asarray(rawm[2 * a:2 * b], dtype=np.float32)
            return ((u[0::2] - 127.5) + 1j * (u[1::2] - 127.5)).astype(np.complex64)
        return np.asarray(rawm[a:b], dtype=np.complex64)

    N = 8192
    dt = 0.20
    hop = int(dt * FS)
    nt = (ntot - N) // hop
    grid = np.arange(-1.10e6, 1.10e6 + 1, 12500.0)
    fr = np.fft.fftshift(np.fft.fftfreq(N, 1 / FS))
    sel = [(fr > o - 9e3) & (fr < o + 9e3) for o in grid]
    win = np.hanning(N)

    spec = np.zeros((len(grid), nt))
    for w in range(nt):
        x = getiq(w * hop, w * hop + N)
        psd = np.abs(np.fft.fftshift(np.fft.fft(x * win))) ** 2
        for ci in range(len(grid)):
            spec[ci, w] = 10 * np.log10(psd[sel[ci]].mean() + 1e-12)

    # robust global noise floor: median of per-channel 5th percentiles
    # (continuous carriers are the minority, so the median still sits on
    # the real noise floor — fixes the self-referential-threshold bug).
    floor = np.median(np.percentile(spec, 5, axis=1))
    act = spec > floor + 7.0
    duty = act.mean(axis=1)

    maxhold = spec.max(axis=1)
    peaks = find_peaks(maxhold, prominence=8, distance=8)[0]

    # per-LCN grant time-bins
    lcn_bins = defaultdict(list)
    for lcn, t in grants:
        wi = int(round(t / dt))
        if 0 <= wi < nt:
            lcn_bins[lcn].append(wi)

    print('\nnoise floor %.1f dB;  %d channels detected\n' % (floor, len(peaks)))
    print('  %-14s %-7s %s' % ('frequency', 'duty', 'identification'))
    matched = {}
    for ci in peaks:
        f = CENTER + grid[ci]
        d = duty[ci]
        rr = [k for k, v in RR.items() if abs(v - f) < 15e3]
        rrtag = ('RR=LCN%d' % rr[0]) if rr else '(not in RR list)'
        if d > 0.90:
            print('  %9.4f MHz  %5.1f%%  CONTINUOUS carrier  %s' % (f / 1e6, d * 100, rrtag))
            continue
        if d < 0.01:
            continue
        # score every LCN: fraction of its grants that land in this channel's bursts
        best = (0.0, None, 0, 0)
        for lcn, bins in lcn_bins.items():
            if len(bins) < 4:
                continue
            hits = sum(1 for wi in bins if act[ci, max(0, wi - 3):wi + 4].any())
            score = hits / len(bins)
            if score > best[0]:
                best = (score, lcn, hits, len(bins))
        score, lcn, hits, tot = best
        if lcn is not None and score >= 0.6:
            matched[lcn] = f
            print('  %9.4f MHz  %5.1f%%  ==> LCN %-2d   %d/%d grants  score %.2f   %s'
                  % (f / 1e6, d * 100, lcn, hits, tot, score, rrtag))
        else:
            s = '  best LCN%d score %.2f' % (lcn, score) if lcn else ''
            print('  %9.4f MHz  %5.1f%%  voice ch, LCN unresolved%s   %s'
                  % (f / 1e6, d * 100, s, rrtag))

    granted = sorted(set(l for l, _ in grants))
    missing = [l for l in granted if l not in matched]
    print('\nLCN map recovered: ' +
          ', '.join('LCN%d=%.4f' % (l, matched[l] / 1e6) for l in sorted(matched)))
    print('LCNs granted but NOT in this capture (out-of-band — need a capture')
    print('covering them): ' + ', '.join('LCN%d' % l for l in missing))


if __name__ == '__main__':
    main()
