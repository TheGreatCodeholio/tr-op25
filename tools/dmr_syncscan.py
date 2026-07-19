#!/usr/bin/env python3
# Scan a DMR dibit stream (one uint8 0-3 per symbol, from dmr_demod.py)
# for base-station frame syncs, in both polarities. Diagnoses whether the
# demod produced valid DMR dibits, and whether the polarity is inverted.
#
#   dmr_syncscan.py <dibits_file>
#
# A real DMR capture shows thousands of near-exact matches in exactly one
# polarity. If the hits are under "inverted", re-run dmr_demod.py with the
# trailing invert arg = 1. If neither polarity hits, the demod is wrong.
#
# Part of tr-op25, GPL-3.0-or-later.

import sys
import numpy as np

# op25 DMR base-station sync dibit patterns (lib/dmr_const.h)
SYNC = {
    'BS voice': [1, 3, 1, 1, 1, 1, 3, 3, 3, 1, 1, 3, 3, 1, 3, 3, 1, 3, 1, 1, 3, 3, 1, 3],
    'BS data':  [3, 1, 3, 3, 3, 3, 1, 1, 1, 3, 3, 1, 1, 3, 1, 1, 3, 1, 3, 3, 1, 1, 3, 1],
}


def main():
    if len(sys.argv) < 2:
        sys.exit("usage: dmr_syncscan.py <dibits_file>")
    d = np.fromfile(sys.argv[1], dtype=np.uint8)
    n = len(d)
    print('%d dibits' % n)
    L = 24
    if n < L + 1:
        sys.exit("too short")
    for name, patt in SYNC.items():
        for inv, label in ((0, 'normal'), (2, 'inverted')):
            # polarity inversion swaps the 4 C4FM levels = XOR each dibit
            # with 0b10 (swaps 1<->3 and 0<->2)
            p = [(x ^ inv) for x in patt]
            acc = np.zeros(n - L, dtype=np.int32)
            for k in range(L):
                acc += (d[k:n - L + k] == p[k])
            best = int(acc.max())
            line = '  %-9s %-9s best=%2d/24  ' % (name, label, best)
            line += '  '.join('>=%d:%d' % (thr, int(np.sum(acc >= thr)))
                               for thr in (24, 22, 19))
            print(line)


if __name__ == '__main__':
    main()
