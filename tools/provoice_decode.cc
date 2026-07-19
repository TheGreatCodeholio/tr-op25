// provoice_decode — feed a demodulated symbol stream through rx_provoice.
//
// Reads hard-decision symbols (uint8 0/1, from tools/edacs_demod.py) into
// a real rx_provoice instance and writes the decoded 8 kHz PCM to a raw
// int16 file. A non-empty output means ProVoice frame sync locked and
// the IMBE path ran — i.e. the channel carried ProVoice voice.
//
//   provoice_decode <bits_file> <out_pcm_s16le> [debug]
//
// Part of tr-op25, GPL-3.0-or-later.

#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <vector>
#include <array>
#include <deque>

#include <gnuradio/msg_queue.h>

#include "rx_provoice.h"
#include "log_ts.h"

using namespace gr::op25_repeater;

int main(int argc, char** argv) {
    if (argc < 3) {
        fprintf(stderr, "usage: %s <bits_file> <out_pcm_s16le> [debug]\n", argv[0]);
        return 2;
    }
    int debug = (argc > 3) ? atoi(argv[3]) : 0;

    FILE* f = fopen(argv[1], "rb");
    if (!f) { perror("open bits"); return 1; }
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    std::vector<uint8_t> bits(n);
    if ((long)fread(bits.data(), 1, n, f) != n) { perror("read"); return 1; }
    fclose(f);

    gr::msg_queue::sptr q = gr::msg_queue::make(0);
    std::array<std::deque<int16_t>, 2> outq;
    log_ts lt;
    rx_provoice dec("provoice", lt, debug, 0, q, outq);
    for (long i = 0; i < n; i++)
        dec.rx_sym(bits[i] & 1);

    FILE* o = fopen(argv[2], "wb");
    if (!o) { perror("open out"); return 1; }
    size_t total = outq[0].size();
    while (!outq[0].empty()) {
        int16_t s = outq[0].front();
        outq[0].pop_front();
        fwrite(&s, sizeof(int16_t), 1, o);
    }
    fclose(o);

    printf("symbols=%ld  audio_samples=%zu  (%.2f s of 8 kHz PCM)\n",
           n, total, total / 8000.0);
    return 0;
}
