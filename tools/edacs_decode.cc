// edacs_decode — feed a demodulated symbol stream through rx_edacs.
//
// Reads a file of hard-decision symbols (one uint8 0/1 per symbol, as
// produced by tools/edacs_demod.py) into a real rx_edacs instance and
// reports the BCH-corrected EDACS control-channel messages it recovers.
// Used to validate the decoder against off-air captures.
//
//   edacs_decode <bits_file> [edacs|edacs-esk] [debug]
//
// Part of tr-op25, GPL-3.0-or-later.

#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <vector>
#include <string>

#include <gnuradio/msg_queue.h>

#include "rx_edacs.h"
#include "op25_msg_types.h"
#include "log_ts.h"

using namespace gr::op25_repeater;

int main(int argc, char** argv) {
    if (argc < 2) {
        fprintf(stderr, "usage: %s <bits_file> [edacs|edacs-esk] [debug]\n", argv[0]);
        return 2;
    }
    const char* opts = (argc > 2) ? argv[2] : "edacs";
    int debug = (argc > 3) ? atoi(argv[3]) : 0;

    FILE* f = fopen(argv[1], "rb");
    if (!f) { perror("open"); return 1; }
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    std::vector<uint8_t> bits(n);
    if ((long)fread(bits.data(), 1, n, f) != n) { perror("read"); return 1; }
    fclose(f);

    gr::msg_queue::sptr q = gr::msg_queue::make(0);
    log_ts lt;
    rx_edacs dec(opts, lt, debug, 0, q);

    // Feed symbols one at a time so each emitted message can be tagged
    // with the symbol index it was decoded at (=> capture timestamp).
    int count = 0;
    for (long i = 0; i < n; i++) {
        dec.rx_sym(bits[i] & 1);
        while (q->count() > 0) {
            gr::message::sptr m = q->delete_head_nowait();
            if (!m) break;
            if (m->type() != get_msg_type(PROTOCOL_EDACS, M_EDACS_MESSAGE))
                continue;
            std::string s = m->to_string();
            if (s.size() != 4) continue;
            uint32_t v = ((uint8_t)s[0] << 24) | ((uint8_t)s[1] << 16) |
                         ((uint8_t)s[2] << 8)  |  (uint8_t)s[3];
            printf("  msg %07X @%ld\n", v & 0x0fffffff, i);
            count++;
        }
    }
    printf("symbols=%ld  BCH-OK messages=%d  (%s)\n", n, count, opts);
    return 0;
}
