// Pipeline smoke test for the ProVoice voice decoder.
//
// ProVoice's framing is proprietary and there is no public spec, so a
// round-trip correctness test would be circular. This test instead
// exercises the decode pipeline end-to-end on synthetic input: it
// confirms that each ProVoice sync variant locks, that a full 736-symbol
// frame triggers decoding, that the pW/pX de-interleave stays in bounds,
// and that the mbelib 7100x4400 IMBE path runs and yields the expected
// amount of PCM — i.e. the wiring is correct and memory-safe. Audio
// *correctness* must still be confirmed against an off-air capture.
//
// Build with -DOP25_BUILD_TESTS=ON.  Part of tr-op25, GPL-3.0-or-later.

#include <cstdio>
#include <cstdint>
#include <vector>
#include <array>
#include <deque>

#include <gnuradio/msg_queue.h>

#include "rx_provoice.h"
#include "frame_sync_magics.h"
#include "log_ts.h"

using namespace gr::op25_repeater;

static int g_fail = 0;
static void check(bool cond, const char* what) {
    fprintf(stderr, "  [%s] %s\n", cond ? "PASS" : "FAIL", what);
    if (!cond) g_fail++;
}

// Deterministic pseudo-random bit, so runs are reproducible.
static uint8_t prbs(int i) {
    uint32_t x = (uint32_t)(i + 1) * 2654435761u;
    return (x >> 16) & 1;
}

// Feed a sync word (32 bits, MSB first) then a full frame of data
// symbols through a fresh decoder; return the PCM sample count produced.
static size_t run_frame(uint64_t sync, bool invert) {
    gr::msg_queue::sptr q = gr::msg_queue::make(0);
    std::array<std::deque<int16_t>, 2> outq;
    log_ts lt;
    rx_provoice dec("provoice", lt, 0, 0, q, outq);

    for (int i = 31; i >= 0; i--) {
        uint8_t b = (sync >> i) & 1;
        dec.rx_sym(invert ? (b ^ 1) : b);
    }
    for (int i = 0; i < PROVOICE_FRAME_SYMS; i++) {
        uint8_t b = prbs(i);
        dec.rx_sym(invert ? (b ^ 1) : b);
    }
    return outq[0].size();
}

int main() {
    fprintf(stderr, "ProVoice decode pipeline:\n");

    // Each sync variant must lock and yield 4 IMBE frames * 160 samples.
    const int expect = 4 * PROVOICE_IMBE_SAMPLES;

    check(run_frame(PROVOICE_SYNC_MAGIC, false) == (size_t)expect,
          "standard sync -> 640 PCM samples");
    check(run_frame(PROVOICE_EA_SYNC_MAGIC, false) == (size_t)expect,
          "EA sync -> 640 PCM samples");
    check(run_frame(PROVOICE_CONV_SYNC_MAGIC, false) == (size_t)expect,
          "conventional sync -> 640 PCM samples");
    check(run_frame(PROVOICE_SYNC_MAGIC, true) == (size_t)expect,
          "inverted-polarity sync -> 640 PCM samples");

    // No sync -> no decode, no output.
    {
        gr::msg_queue::sptr q = gr::msg_queue::make(0);
        std::array<std::deque<int16_t>, 2> outq;
        log_ts lt;
        rx_provoice dec("provoice", lt, 0, 0, q, outq);
        for (int i = 0; i < PROVOICE_FRAME_SYMS * 2; i++)
            dec.rx_sym(0);                       // steady level, never a sync
        check(outq[0].empty(), "no sync -> no audio produced");
    }

    // Two consecutive frames must both decode (re-sync between frames).
    {
        gr::msg_queue::sptr q = gr::msg_queue::make(0);
        std::array<std::deque<int16_t>, 2> outq;
        log_ts lt;
        rx_provoice dec("provoice", lt, 0, 0, q, outq);
        for (int f = 0; f < 2; f++) {
            for (int i = 31; i >= 0; i--)
                dec.rx_sym((PROVOICE_SYNC_MAGIC >> i) & 1);
            for (int i = 0; i < PROVOICE_FRAME_SYMS; i++)
                dec.rx_sym(prbs(i));
        }
        check(outq[0].size() == (size_t)expect * 2,
              "two frames -> 1280 PCM samples");
    }

    fprintf(stderr, "\n%s (%d failure%s)\n",
            g_fail ? "TESTS FAILED" : "ALL TESTS PASSED",
            g_fail, g_fail == 1 ? "" : "s");
    return g_fail ? 1 : 0;
}
