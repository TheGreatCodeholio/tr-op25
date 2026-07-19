// nxdn_iq_decode — decode NXDN straight from an IQ capture using op25's
// real demodulator chain.
//
// Mirrors dmr_iq_decode: a C4FM front end at 4800 sym/s — freq-xlate ->
// PLL FM demod -> noise filter -> symbol matched filter -> op25
// fsk4_demod -> fsk4_slicer -> frame_assembler. Because op25's rx_sync
// NXDN decoder is symbol-rate-agnostic, this 4800 sym/s front end
// decodes NXDN 9600 (12.5 kHz, 4800 sym/s); NXDN 4800 (6.25 kHz,
// 2400 sym/s) would need a half-rate front end (not this harness).
//
// Reports the NXDN signaling frames recovered from the message queue
// (CAC / SACCH / FACCH / UDCH) and timeouts.
//
//   nxdn_iq_decode <iq_file> <offset_hz> [dur_s] [debug]
//
// Part of tr-op25, GPL-3.0-or-later.

#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <cmath>
#include <string>
#include <vector>

#include <boost/log/core.hpp>
#include <boost/log/trivial.hpp>
#include <boost/log/expressions.hpp>

#include <gnuradio/top_block.h>
#include <gnuradio/blocks/file_source.h>
#include <gnuradio/blocks/head.h>
#include <gnuradio/blocks/null_sink.h>
#include <gnuradio/blocks/multiply_const.h>
#include <gnuradio/blocks/short_to_float.h>
#include <gnuradio/blocks/wavfile_sink.h>
#include <gnuradio/filter/freq_xlating_fir_filter.h>
#include <gnuradio/filter/fir_filter_blk.h>
#include <gnuradio/filter/firdes.h>
#include <gnuradio/fft/window.h>
#include <gnuradio/analog/pll_freqdet_cf.h>
#include <gnuradio/msg_queue.h>

#include "op25_repeater/fsk4_demod_ff.h"
#include "op25_repeater/fsk4_slicer_fb.h"
#include "op25_repeater/frame_assembler.h"
#include "op25_msg_types.h"

int main(int argc, char** argv) {
    if (argc < 3) {
        fprintf(stderr,
            "usage: %s <iq_file> <offset_hz> [dur_s] [debug] [sym_rate] [wav_prefix]\n"
            "       sym_rate defaults to 4800 (NXDN 9600); use 2400 for NXDN 4800.\n"
            "       wav_prefix writes <prefix>_slot0.wav for decoded voice (8 kHz PCM).\n",
            argv[0]);
        return 2;
    }
    const char* iq = argv[1];
    double offset = atof(argv[2]);
    double dur = (argc > 3) ? atof(argv[3]) : 0.0;       // 0 = whole file
    int debug = (argc > 4) ? atoi(argv[4]) : 0;
    double sym_rate = (argc > 5) ? atof(argv[5]) : 4800.0;

    boost::log::core::get()->set_filter(
        boost::log::trivial::severity >= boost::log::trivial::warning);

    const double in_rate   = 2.4e6;
    const double sps       = 5.0;
    const double chan_rate = sym_rate * sps;             // 4800→24000, 2400→12000
    const int    decim     = (int)(in_rate / chan_rate); // 4800→100, 2400→200
    const double pi        = M_PI;

    auto tb  = gr::make_top_block("nxdn_iq_decode");
    auto src = gr::blocks::file_source::make(sizeof(gr_complex), iq, false);

    // Channel filter cutoff scales with the symbol rate so the same
    // chain works for 12.5 kHz (NXDN 9600 / DMR) and 6.25 kHz (NXDN 4800)
    // channels — half the symbol rate, half the channel bandwidth.
    auto ch_taps = gr::filter::firdes::low_pass(1.0, in_rate,
                       sym_rate * (7000.0 / 4800.0),
                       sym_rate * (3000.0 / 4800.0));
    auto xlate = gr::filter::freq_xlating_fir_filter_ccf::make(decim, ch_taps, offset, in_rate);

    double f2n = pi / (chan_rate / 2.0);
    double fd  = sym_rate / 8.0;     // 4800→600 (DMR/NXDN 9600), 2400→300 (NXDN 4800)
    auto pll = gr::analog::pll_freqdet_cf::make((sym_rate / 2.0 * 1.2) * f2n,
                                                ( 3 * fd * 1.9) * f2n,
                                                (-3 * fd * 1.9) * f2n);
    auto amp = gr::blocks::multiply_const_ff::make(1.0 / (fd * f2n));

    auto nf_taps = gr::filter::firdes::low_pass_2(1.0, chan_rate,
                       sym_rate / 2.0 * 1.175, sym_rate / 2.0 * 0.125,
                       20.0, gr::fft::window::WIN_KAISER, 6.76);
    auto noise = gr::filter::fir_filter_fff::make(1, nf_taps);

    std::vector<float> sym_taps((size_t)sps, 1.0f / (float)sps);
    auto symf = gr::filter::fir_filter_fff::make(1, sym_taps);

    auto tune_q = gr::msg_queue::make(20);
    auto fsk4 = gr::op25_repeater::fsk4_demod_ff::make(tune_q, chan_rate, sym_rate);

    std::vector<float> slices{-2.0f, 0.0f, 2.0f, 4.0f};
    auto slicer = gr::op25_repeater::fsk4_slicer_fb::make(0, debug, slices);

    auto rx_q = gr::msg_queue::make(0);
    // frame_assembler dispatches "nxdn" (no special keyword match) to
    // rx_sync, which auto-detects the NXDN frame sync.
    auto fa = gr::op25_repeater::frame_assembler::make("nxdn", debug, 0, rx_q, false);

    std::string wav_prefix = (argc > 6) ? argv[6] : "";

    auto s1 = gr::blocks::null_sink::make(sizeof(int16_t));  // NXDN is slot-0 only

    if (dur > 0.0) {
        auto head = gr::blocks::head::make(sizeof(gr_complex),
                                           (uint64_t)(dur * in_rate));
        tb->connect(src, 0, head, 0);
        tb->connect(head, 0, xlate, 0);
    } else {
        tb->connect(src, 0, xlate, 0);
    }
    tb->connect(xlate, 0, pll, 0);
    tb->connect(pll, 0, amp, 0);
    tb->connect(amp, 0, noise, 0);
    tb->connect(noise, 0, symf, 0);
    tb->connect(symf, 0, fsk4, 0);
    tb->connect(fsk4, 0, slicer, 0);
    tb->connect(slicer, 0, fa, 0);
    tb->connect(fa, 1, s1, 0);

    // slot 0 carries the decoded voice. Either discard it (default) or
    // route it through int16 -> float -> wavfile_sink and dump to disk
    // for listening verification.
    if (wav_prefix.empty()) {
        auto s0 = gr::blocks::null_sink::make(sizeof(int16_t));
        tb->connect(fa, 0, s0, 0);
    } else {
        std::string wav_path = wav_prefix + "_slot0.wav";
        auto s2f = gr::blocks::short_to_float::make(1, 32768.0f);
        auto wav = gr::blocks::wavfile_sink::make(wav_path.c_str(), 1, 8000,
                       gr::blocks::FORMAT_WAV, gr::blocks::FORMAT_PCM_16);
        tb->connect(fa, 0, s2f, 0);
        tb->connect(s2f, 0, wav, 0);
        fprintf(stderr, "writing slot 0 audio to %s\n", wav_path.c_str());
    }

    fprintf(stderr, "decoding %s  offset=%+.0f Hz  sym_rate=%.0f  %s ...\n",
            iq, offset, sym_rate, dur > 0 ? "(limited)" : "(whole file)");
    tb->run();

    // --- drain the queue, reporting only NXDN messages ---
    int cac = 0, sacch = 0, facch = 0, udch = 0, timeout = 0, total = 0;
    int cac_shown = 0, sacch_shown = 0, facch_shown = 0, udch_shown = 0;
    while (rx_q->count() > 0) {
        gr::message::sptr m = rx_q->delete_head_nowait();
        if (!m) break;
        long t = m->type();
        int proto = (int)((t >> 16) & 0xffff);
        int sub   = (int16_t)(t & 0xffff);
        if (proto != PROTOCOL_NXDN)
            continue;
        total++;
        std::string s = m->to_string();
        unsigned lich = s.size() ? (unsigned char)s[0] : 0;
        auto dump = [&](const char* tag) {
            printf("  %-6s LICH=%02x  ", tag, lich);
            for (size_t i = 1; i < s.size(); i++) printf("%02x", (unsigned char)s[i]);
            printf("\n");
        };
        switch (sub) {
        case M_NXDN_CAC:
            cac++;
            if (cac_shown < 24 && s.size() >= 2) { dump("CAC");   cac_shown++; }
            break;
        case M_NXDN_FACCH:
            facch++;
            if (facch_shown < 16 && s.size() >= 2) { dump("FACCH"); facch_shown++; }
            break;
        case M_NXDN_SACCH:
            sacch++;
            if (sacch_shown < 16 && s.size() >= 2) { dump("SACCH"); sacch_shown++; }
            break;
        case M_NXDN_UDCH:
            udch++;
            if (udch_shown < 8  && s.size() >= 2) { dump("UDCH");  udch_shown++; }
            break;
        case M_NXDN_TIMEOUT:
            timeout++;
            break;
        }
    }

    printf("\nNXDN messages=%d\n", total);
    if (cac)     printf("  CAC          %d\n", cac);
    if (facch)   printf("  FACCH        %d\n", facch);
    if (sacch)   printf("  SACCH        %d\n", sacch);
    if (udch)    printf("  UDCH         %d\n", udch);
    if (timeout) printf("  (timeout)    %d\n", timeout);
    return 0;
}
