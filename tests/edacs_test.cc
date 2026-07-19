// Synthetic decode tests for the EDACS control-channel decoder.
//
// These tests synthesize EDACS frames (sync + six 40-bit message copies
// with BCH and the inverted middle copy) and feed them symbol-by-symbol
// through a real rx_edacs instance, asserting that the corrected message
// words come back out of the message queue. They prove the framing, the
// majority vote, the BCH(40,28) implementation and ESK descrambling
// without needing an off-air capture.
//
// Build with -DOP25_BUILD_TESTS=ON.  This file is part of tr-op25 and is
// licensed GPL-3.0-or-later.

#include <cstdio>
#include <cstdint>
#include <vector>
#include <string>

#include <gnuradio/msg_queue.h>

#include "rx_edacs.h"
#include "edacs_bch.h"
#include "frame_sync_magics.h"
#include "op25_msg_types.h"
#include "log_ts.h"

using namespace gr::op25_repeater;

static int g_fail = 0;
static void check(bool cond, const char* what) {
    fprintf(stderr, "  [%s] %s\n", cond ? "PASS" : "FAIL", what);
    if (!cond) g_fail++;
}

static const uint64_t MASK40 = 0xffffffffffULL;

// Append the low nbits of value to v, most-significant bit first.
static void push_bits(std::vector<uint8_t>& v, uint64_t value, int nbits, bool invert) {
    for (int i = nbits - 1; i >= 0; i--) {
        uint8_t b = (value >> i) & 1;
        v.push_back(invert ? (b ^ 1) : b);
    }
}

// Build a 288-symbol EDACS frame carrying two message words.
static std::vector<uint8_t> build_frame(uint32_t msgA, uint32_t msgB,
                                        bool invert = false,
                                        uint64_t sync = EDACS_FRAME_SYNC_MAGIC) {
    std::vector<uint8_t> v;
    uint64_t cwA = edacs_bch_encode(msgA);
    uint64_t cwB = edacs_bch_encode(msgB);
    push_bits(v, sync, 48, invert);
    push_bits(v, cwA, 40, invert);            // copy 1
    push_bits(v, (~cwA) & MASK40, 40, invert); // copy 2 — transmitted inverted
    push_bits(v, cwA, 40, invert);            // copy 3
    push_bits(v, cwB, 40, invert);            // copy 4
    push_bits(v, (~cwB) & MASK40, 40, invert); // copy 5 — transmitted inverted
    push_bits(v, cwB, 40, invert);            // copy 6
    return v;
}

// Run a symbol stream through a fresh decoder and collect emitted words.
static std::vector<uint32_t> decode(const std::vector<uint8_t>& syms,
                                    const char* options) {
    gr::msg_queue::sptr q = gr::msg_queue::make(0);
    log_ts lt;
    rx_edacs dec(options, lt, 0, 0, q);
    for (uint8_t s : syms)
        dec.rx_sym(s);

    std::vector<uint32_t> out;
    while (q->count() > 0) {
        gr::message::sptr m = q->delete_head_nowait();
        if (!m) break;
        if (m->type() != get_msg_type(PROTOCOL_EDACS, M_EDACS_MESSAGE))
            continue;
        std::string s = m->to_string();
        if (s.size() != 4) continue;
        out.push_back(((uint8_t)s[0] << 24) | ((uint8_t)s[1] << 16) |
                      ((uint8_t)s[2] << 8)  |  (uint8_t)s[3]);
    }
    return out;
}

int main() {
    // ---- BCH(40,28): known-answer vectors (offline dsd-fme oracle) -------
    fprintf(stderr, "EDACS BCH(40,28) known-answer vectors:\n");
    struct { uint32_t msg; uint64_t cw; } bch[] = {
        {0x0000000, 0x0000000000ULL}, {0x0000001, 0x0000001539ULL},
        {0x0000002, 0x0000002A72ULL}, {0x0000004, 0x00000041DDULL},
        {0x0000008, 0x00000083BAULL}, {0x0000010, 0x0000010774ULL},
        {0x8000000, 0x80000007D7ULL}, {0x1234567, 0x1234567F9DULL},
        {0x0ABCDEF, 0x0ABCDEFEB8ULL}, {0x5555555, 0x5555555676ULL},
        {0x0AAAAAA, 0x0AAAAAA51CULL}, {0x0F0F0F0, 0x0F0F0F08CCULL},
        {0x1FFFFFF, 0x1FFFFFFA1DULL}, {0x0000100, 0x00001009D6ULL},
    };
    for (auto& v : bch) {
        char buf[64];
        snprintf(buf, sizeof buf, "encode 0x%07X -> 0x%010llX",
                 v.msg, (unsigned long long)v.cw);
        check(edacs_bch_encode(v.msg) == v.cw, buf);
        check(edacs_bch_check(v.cw), "check accepts valid codeword");
        check(!edacs_bch_check(v.cw ^ 1ULL), "check rejects flipped parity bit");
    }

    // ---- end-to-end framing ---------------------------------------------
    fprintf(stderr, "EDACS frame decode:\n");
    {
        auto out = decode(build_frame(0x1234567, 0x0ABCDEF), "edacs");
        check(out.size() == 2, "clean frame -> 2 messages");
        if (out.size() == 2) {
            check(out[0] == 0x1234567, "message A correct");
            check(out[1] == 0x0ABCDEF, "message B correct");
        }
    }

    // two back-to-back frames must both decode (re-sync between frames)
    {
        std::vector<uint8_t> s;
        for (int i = 0; i < 64; i++) s.push_back(i & 1);   // leading dotting
        auto f1 = build_frame(0x1111111, 0x2222222);
        auto f2 = build_frame(0x3333333, 0x4444444);
        s.insert(s.end(), f1.begin(), f1.end());
        s.insert(s.end(), f2.begin(), f2.end());
        auto out = decode(s, "edacs");
        check(out.size() == 4, "two frames -> 4 messages");
        if (out.size() == 4)
            check(out[0] == 0x1111111 && out[1] == 0x2222222 &&
                  out[2] == 0x3333333 && out[3] == 0x4444444,
                  "all four messages correct");
    }

    // inverted slicer polarity
    {
        auto out = decode(build_frame(0x1234567, 0x0ABCDEF, true), "edacs");
        check(out.size() == 2 && out[0] == 0x1234567 && out[1] == 0x0ABCDEF,
              "inverted-polarity frame decodes");
    }

    // ESK descrambling: over-air word is scrambled, decoder recovers it
    {
        uint32_t realA = 0x1234567, realB = 0x0654321;
        uint32_t otaA = realA ^ (EDACS_ESK_MASK << 20);
        uint32_t otaB = realB ^ (EDACS_ESK_MASK << 20);
        auto out = decode(build_frame(otaA, otaB), "edacs-esk");
        check(out.size() == 2 && out[0] == realA && out[1] == realB,
              "ESK frame descrambles to real words");
    }

    // sync tolerates a couple of bit errors (threshold is 3)
    {
        auto f = build_frame(0x1234567, 0x0ABCDEF);
        f[3] ^= 1; f[10] ^= 1;                  // two errored sync bits
        auto out = decode(f, "edacs");
        check(out.size() == 2 && out[0] == 0x1234567,
              "frame still locks with 2 sync bit errors");
    }

    // majority vote repairs a single-copy bit error
    {
        auto f = build_frame(0x1234567, 0x0ABCDEF);
        f[48 + 5] ^= 1;                          // one bad bit in copy 1 of A
        auto out = decode(f, "edacs");
        check(out.size() == 2 && out[0] == 0x1234567,
              "vote repairs single-copy error in message A");
    }

    // an error in all three copies of A fails BCH; B still survives
    {
        auto f = build_frame(0x1234567, 0x0ABCDEF);
        f[48 + 5] ^= 1; f[88 + 5] ^= 1; f[128 + 5] ^= 1;  // all copies of A
        auto out = decode(f, "edacs");
        check(out.size() == 1 && out[0] == 0x0ABCDEF,
              "corrupt message A dropped, message B kept");
    }

    fprintf(stderr, "\n%s (%d failure%s)\n",
            g_fail ? "TESTS FAILED" : "ALL TESTS PASSED",
            g_fail, g_fail == 1 ? "" : "s");
    return g_fail ? 1 : 0;
}
