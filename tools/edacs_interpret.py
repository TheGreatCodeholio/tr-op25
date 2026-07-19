#!/usr/bin/env python3
# EDACS Standard / Networked (AFS-addressed) message interpreter.
#
# Validation aid for rx_edacs: classifies the BCH-corrected 28-bit
# message words dumped by edacs_decode, builds a timestamped call log
# (talkgroup DEC + AFS, analog/digital, emergency, LCN), and resolves
# talkgroups against a RadioReference CSV export.
#
#   edacs_interpret.py <edacs_decode_output.txt> [baud] [tg_csv]
#
# Message layout follows TIA/EIA TSB 69.3 as implemented in dsd-fme
# (Standard-mode branch):
#   MT-A = bits 27:25
#     0..3 -> Voice Group Channel Assignment
#              digital = MT-A & 2, emergency = MT-A & 1
#              LCN = bits 16:12, talkgroup = bits 10:0
#     5 -> Data Call, 6 -> Login Ack
#     7 -> MT-B = bits 24:22
#            3 -> Voice Channel Update
#                 MT-C = bits 21:20, digital = MT-C & 1
#                 LCN = bits 19:15, talkgroup = bits 10:0
#            0 -> Status/Message Ack, 1 -> Interconnect
#
# Part of tr-op25, GPL-3.0-or-later.

import sys
import os
import csv
from collections import Counter


def afs(dec):
    # 4-4-3 Agency-Fleet-Subfleet split
    return '%02d-%02d%d' % ((dec >> 7) & 0xF, (dec >> 3) & 0xF, dec & 0x7)


def load_tgdb(path):
    db = {}
    if path and os.path.exists(path):
        with open(path, newline='') as f:
            for row in csv.DictReader(f):
                try:
                    dec = int(row['Decimal'])
                except (KeyError, ValueError):
                    continue
                db[dec] = (row.get('Alpha Tag', '').strip(),
                           row.get('Mode', '').strip().upper(),
                           row.get('Category', '').strip())
    return db


def main():
    a = sys.argv[1:]
    src = a[0] if len(a) > 0 else '/tmp/cc5.txt'
    baud = float(a[1]) if len(a) > 1 else 9600.0
    csvp = a[2] if len(a) > 2 else os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                                'trs_tg_841.csv')
    tgdb = load_tgdb(csvp)
    print('talkgroup database: %d entries' % len(tgdb))

    msgs = []
    for line in open(src):
        p = line.split()
        if len(p) >= 2 and p[0] == 'msg':
            sym = int(p[2][1:]) if len(p) >= 3 and p[2].startswith('@') else -1
            msgs.append((int(p[1], 16), sym / baud if sym >= 0 else -1.0))

    kinds = Counter()
    voice = []                          # (t, tg, lcn, digital, emergency)
    for m, t in msgs:
        mt_a = (m >> 25) & 0x7
        if mt_a in (0, 1, 2, 3):
            kinds['Voice Group Channel Assignment'] += 1
            voice.append((t, m & 0x7FF, (m >> 12) & 0x1F, bool(mt_a & 2), bool(mt_a & 1)))
        elif mt_a == 5:
            kinds['Data Call Channel Assignment'] += 1
        elif mt_a == 6:
            kinds['Login Acknowledge'] += 1
        elif mt_a == 7:
            mt_b = (m >> 22) & 0x7
            if mt_b == 3:
                mt_c = (m >> 20) & 0x3
                if (m >> 14) & 1:
                    kinds['Voice Individual Channel Update'] += 1
                else:
                    kinds['Voice Group Channel Update'] += 1
                    voice.append((t, m & 0x7FF, (m >> 15) & 0x1F,
                                  bool(mt_c & 1), bool((m >> 13) & 1)))
            elif mt_b == 0:
                kinds['Status / Message Ack'] += 1
            elif mt_b == 1:
                kinds['Interconnect Channel Assignment'] += 1
            else:
                kinds['MT-A 7 / MT-B %d (system)' % mt_b] += 1
        else:
            kinds['MT-A %d' % mt_a] += 1

    print('total messages: %d' % len(msgs))
    for k, c in kinds.most_common():
        print('  %-38s %5d' % (k, c))

    # collapse grants/updates into calls. Several calls run at once and
    # the control channel interleaves their updates, so track an open
    # call per (tg, lcn) — not just the most recent one.
    voice.sort()
    open_calls = {}
    calls = []
    for t, tg, lcn, dig, em in voice:
        c = open_calls.get((tg, lcn))
        if c is not None and t - c['last'] < 6.0:
            c['last'] = t; c['n'] += 1
            c['dig'] = c['dig'] or dig
            c['em'] = c['em'] or em
        else:
            c = dict(t=t, tg=tg, lcn=lcn, dig=dig, em=em, n=1, last=t)
            open_calls[(tg, lcn)] = c
            calls.append(c)

    n_dig = sum(1 for c in calls if c['dig'])
    print('\ncall log — %d calls  (%d analog, %d digital):'
          % (len(calls), len(calls) - n_dig, n_dig))
    print('  %-8s %-5s %-6s %-7s %-9s %-3s %-3s %-20s %s'
          % ('time', 'dur', 'DEC', 'AFS', 'decoded', 'LCN', 'RR', 'talkgroup', 'category'))

    agree = known = 0
    for c in calls:
        name, rrmode, cat = tgdb.get(c['tg'], ('', '', ''))
        dmode = ('Digital' if c['dig'] else 'Analog') + ('+E' if c['em'] else '')
        flag = ''
        if rrmode:
            known += 1
            if (rrmode in ('D', 'DE')) == c['dig']:
                agree += 1
            else:
                flag = ' <-- decoded/RR mode mismatch'
        print('  %6.1fs  %4.1fs %-6d %-7s %-9s %-3d %-3s %-20s %s%s'
              % (c['t'], c['last'] - c['t'], c['tg'], afs(c['tg']), dmode,
                 c['lcn'], rrmode or '?', (name or '(unknown TG)')[:20], cat[:26], flag))

    if known:
        print('\nanalog/digital cross-check vs RadioReference: %d/%d agree (%.0f%%)'
              % (agree, known, 100.0 * agree / known))


if __name__ == '__main__':
    main()
