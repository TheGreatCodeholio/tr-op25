#!/usr/bin/env python3
# Quick averaged power spectrum of a complex-float32 IQ capture, used to
# find which channels are active before pointing a decoder at them.
#
# Samples N chunks evenly across the file, FFTs each, averages, and
# reports contiguous bins more than `threshold_db` above the noise floor.
# Output rows are sorted by absolute RF, with peak dB and approximate
# bandwidth.
#
#   iq_spectrum.py <iq_file> <center_hz> [samp_rate=2.4e6] [chunk=65536] [n_chunks=200] [threshold_db=10]
#
# Part of tr-op25, GPL-3.0-or-later.

import os
import sys
import numpy as np


def main():
    if len(sys.argv) < 3:
        sys.exit("usage: iq_spectrum.py <iq_file> <center_hz> "
                 "[samp_rate=2.4e6] [chunk=65536] [n_chunks=200] [threshold_db=10]")

    iq = sys.argv[1]
    center = float(sys.argv[2])
    samp_rate = float(sys.argv[3]) if len(sys.argv) > 3 else 2.4e6
    chunk = int(sys.argv[4]) if len(sys.argv) > 4 else 65536
    n_chunks = int(sys.argv[5]) if len(sys.argv) > 5 else 200
    threshold_db = float(sys.argv[6]) if len(sys.argv) > 6 else 10.0

    filesize = os.path.getsize(iq)
    total_samples = filesize // 8   # complex float32 = 8 bytes
    print('file: %s  size=%.2fGB  samples=%.1fM  duration=%.1fs'
          % (iq, filesize / 1e9, total_samples / 1e6, total_samples / samp_rate))
    print('center=%.4f MHz  samp_rate=%.0f  chunk=%d  n_chunks=%d  threshold=%+.1fdB above noise'
          % (center / 1e6, samp_rate, chunk, n_chunks, threshold_db))

    if total_samples < chunk:
        sys.exit('file too small')

    step = max(1, (total_samples - chunk) // max(1, n_chunks - 1))
    window = np.hanning(chunk).astype(np.float32)
    psd = np.zeros(chunk, dtype=np.float64)
    used = 0

    with open(iq, 'rb') as fp:
        for i in range(n_chunks):
            pos = i * step
            if pos + chunk > total_samples:
                break
            fp.seek(pos * 8)
            data = np.fromfile(fp, dtype=np.complex64, count=chunk)
            if len(data) < chunk:
                break
            spec = np.fft.fftshift(np.fft.fft(data * window))
            psd += np.abs(spec) ** 2
            used += 1

    psd /= max(1, used)
    psd_db = 10.0 * np.log10(psd + 1e-30)
    floor = float(np.median(psd_db))
    cutoff = floor + threshold_db
    freqs = np.linspace(-samp_rate / 2, samp_rate / 2, chunk, endpoint=False)

    print('n_chunks=%d  noise_floor=%+.1fdB  cutoff=%+.1fdB' % (used, floor, cutoff))
    print()

    # Walk the spectrum, gathering contiguous runs above cutoff. Report
    # the peak position (RF), peak power, and approximate bandwidth.
    above = psd_db >= cutoff
    in_band = False
    start = 0
    peak_db = -1000.0
    peak_idx = 0
    bands = []
    for i in range(len(psd_db)):
        if above[i]:
            if not in_band:
                in_band = True
                start = i
                peak_db = psd_db[i]
                peak_idx = i
            elif psd_db[i] > peak_db:
                peak_db = psd_db[i]
                peak_idx = i
        else:
            if in_band:
                in_band = False
                width = i - start
                if width >= 2:
                    bands.append((freqs[peak_idx], peak_db, freqs[i - 1] - freqs[start]))
    if in_band:
        width = len(psd_db) - start
        if width >= 2:
            bands.append((freqs[peak_idx], peak_db, freqs[-1] - freqs[start]))

    if not bands:
        print('(no bands above threshold)')
        return

    print('%-9s  %-12s  %-8s  %s' % ('offset Hz', 'RF (MHz)', 'peak dB', 'bw Hz'))
    for off, pk, bw in sorted(bands, key=lambda b: b[0]):
        print('  %+9.0f   %12.4f   %+6.1f    %6.0f' % (off, (center + off) / 1e6, pk, bw))


if __name__ == '__main__':
    main()
