// dmr_decode — feed a demodulated DMR dibit stream through op25's rx_sync.
//
// Reads a file of DMR symbols (one uint8 dibit 0-3 per symbol, from
// tools/dmr_demod.py) into a real rx_sync instance and reports the DMR
// frames it recovers — CSBKs (now CRC-validated), MBC, CACH Short LC,
// voice LC. Used to validate the DMR trunking decode against captures.
//
//   dmr_decode <dibits_file> [debug]
//
// Part of tr-op25, GPL-3.0-or-later.

#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <vector>
#include <string>
#include <array>
#include <deque>

#include <gnuradio/msg_queue.h>

#include "rx_sync.h"
#include "op25_msg_types.h"
#include "log_ts.h"

using namespace gr::op25_repeater;

static const char* dmr_sub_name(int sub) {
    switch (sub) {
        case M_DMR_CACH_SLC:  return "CACH Short-LC";
        case M_DMR_CACH_CSBK: return "CACH CSBK";
        case M_DMR_SLOT_PI:   return "PI header";
        case M_DMR_SLOT_VLC:  return "Voice LC";
        case M_DMR_SLOT_TLC:  return "Terminator LC";
        case M_DMR_SLOT_CSBK: return "CSBK";
        case M_DMR_SLOT_MBC:  return "MBC";
        case M_DMR_SLOT_ELC:  return "Embedded LC";
        case M_DMR_SLOT_ERC:  return "Embedded RC";
        case M_DMR_SLOT_ESB:  return "Embedded SB";
        default:              return "?";
    }
}

static void put_hex(const std::string& s) {
    for (unsigned char c : s)
        printf("%02x", c);
}

int main(int argc, char** argv) {
    if (argc < 2) {
        fprintf(stderr, "usage: %s <dibits_file> [debug]\n", argv[0]);
        return 2;
    }
    int debug = (argc > 2) ? atoi(argv[2]) : 0;

    FILE* f = fopen(argv[1], "rb");
    if (!f) { perror("open"); return 1; }
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    std::vector<uint8_t> sym(n);
    if ((long)fread(sym.data(), 1, n, f) != n) { perror("read"); return 1; }
    fclose(f);

    gr::msg_queue::sptr q = gr::msg_queue::make(0);
    std::array<std::deque<int16_t>, 2> outq;
    log_ts lt;
    rx_sync dec("dmr", lt, debug, 0, q, outq, false);
    for (long i = 0; i < n; i++)
        dec.rx_sym(sym[i] & 3);

    int counts[12] = {0};
    int csbk_shown = 0, slc_shown = 0, dmr_total = 0;
    while (q->count() > 0) {
        gr::message::sptr m = q->delete_head_nowait();
        if (!m) break;
        long t = m->type();
        int proto = (int)((t >> 16) & 0xffff);
        int sub   = (int16_t)(t & 0xffff);
        if (proto != PROTOCOL_DMR)
            continue;
        dmr_total++;
        if (sub >= 0 && sub < 12)
            counts[sub]++;
        std::string s = m->to_string();
        if (sub == M_DMR_SLOT_CSBK && csbk_shown < 48) {
            printf("  CSBK            "); put_hex(s); printf("\n");
            csbk_shown++;
        } else if (sub == M_DMR_CACH_SLC && slc_shown < 24) {
            printf("  CACH Short-LC   slco=%X  ",
                   s.size() ? (unsigned char)s[0] & 0xf : 0);
            put_hex(s); printf("\n");
            slc_shown++;
        }
    }

    printf("\nsymbols=%ld  DMR messages=%d\n", n, dmr_total);
    for (int i = 0; i < 12; i++)
        if (counts[i])
            printf("  %-16s %d\n", dmr_sub_name(i), counts[i]);
    return 0;
}
