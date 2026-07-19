// dmr_iq_decode — decode DMR straight from an IQ capture using op25's
// real demodulator chain.
//
// Replicates trunk-recorder's DMR recorder front end: freq-xlate ->
// PLL FM demod -> noise filter -> symbol matched filter -> op25
// fsk4_demod -> fsk4_slicer -> frame_assembler. Reports the DMR frames
// (CSBK / MBC / CACH Short-LC / voice LC) recovered from the message
// queue. CSBKs reported here have passed op25's CSBK CRC check.
//
//   dmr_iq_decode <iq_file> <offset_hz> [dur_s] [debug]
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

int main(int argc, char** argv) {
    if (argc < 3) {
        fprintf(stderr,
            "usage: %s <iq_file> <offset_hz> [dur_s] [debug] [wav_prefix]\n"
            "       wav_prefix writes <prefix>_slot0.wav and _slot1.wav (8 kHz PCM)\n"
            "       for any decoded voice — leave unset to discard audio.\n",
            argv[0]);
        return 2;
    }
    const char* iq = argv[1];
    double offset = atof(argv[2]);
    double dur = (argc > 3) ? atof(argv[3]) : 0.0;       // 0 = whole file
    int debug = (argc > 4) ? atoi(argv[4]) : 0;
    std::string wav_prefix = (argc > 5) ? argv[5] : "";

    // silence op25's boost-log debug chatter so the output stays readable
    boost::log::core::get()->set_filter(
        boost::log::trivial::severity >= boost::log::trivial::warning);

    const double in_rate   = 2.4e6;
    const double sym_rate  = 4800.0;
    const double sps       = 5.0;
    const double chan_rate = sym_rate * sps;             // 24000
    const int    decim     = (int)(in_rate / chan_rate); // 100
    const double pi        = M_PI;

    // --- flowgraph: replicates trunk-recorder's DMR recorder front end ---
    auto tb  = gr::make_top_block("dmr_iq_decode");
    auto src = gr::blocks::file_source::make(sizeof(gr_complex), iq, false);

    auto ch_taps = gr::filter::firdes::low_pass(1.0, in_rate, 7000.0, 3000.0);
    auto xlate = gr::filter::freq_xlating_fir_filter_ccf::make(decim, ch_taps, offset, in_rate);

    // PLL frequency-detector FM demod (same constants as dmr_recorder)
    double f2n = pi / (chan_rate / 2.0);
    double fd  = 600.0;
    auto pll = gr::analog::pll_freqdet_cf::make((sym_rate / 2.0 * 1.2) * f2n,
                                                ( 3 * fd * 1.9) * f2n,
                                                (-3 * fd * 1.9) * f2n);
    auto amp = gr::blocks::multiply_const_ff::make(1.0 / (fd * f2n));

    auto nf_taps = gr::filter::firdes::low_pass_2(1.0, chan_rate,
                       sym_rate / 2.0 * 1.175, sym_rate / 2.0 * 0.125,
                       20.0, gr::fft::window::WIN_KAISER, 6.76);
    auto noise = gr::filter::fir_filter_fff::make(1, nf_taps);

    std::vector<float> sym_taps((size_t)sps, 1.0f / (float)sps);  // matched filter
    auto symf = gr::filter::fir_filter_fff::make(1, sym_taps);

    auto tune_q = gr::msg_queue::make(20);
    auto fsk4 = gr::op25_repeater::fsk4_demod_ff::make(tune_q, chan_rate, sym_rate);

    std::vector<float> slices{-2.0f, 0.0f, 2.0f, 4.0f};
    auto slicer = gr::op25_repeater::fsk4_slicer_fb::make(0, debug, slices);

    auto rx_q = gr::msg_queue::make(0);
    auto fa = gr::op25_repeater::frame_assembler::make("dmr", debug, 0, rx_q, false);

    // Both DMR slots can carry voice. Either discard (null_sink) or
    // route int16 PCM -> float -> wavfile_sink and dump to disk for
    // listening verification.
    gr::basic_block_sptr s0, s1;
    if (wav_prefix.empty()) {
        s0 = gr::blocks::null_sink::make(sizeof(int16_t));
        s1 = gr::blocks::null_sink::make(sizeof(int16_t));
    } else {
        std::string p0 = wav_prefix + "_slot0.wav";
        std::string p1 = wav_prefix + "_slot1.wav";
        auto s2f0 = gr::blocks::short_to_float::make(1, 32768.0f);
        auto s2f1 = gr::blocks::short_to_float::make(1, 32768.0f);
        auto w0 = gr::blocks::wavfile_sink::make(p0.c_str(), 1, 8000,
                      gr::blocks::FORMAT_WAV, gr::blocks::FORMAT_PCM_16);
        auto w1 = gr::blocks::wavfile_sink::make(p1.c_str(), 1, 8000,
                      gr::blocks::FORMAT_WAV, gr::blocks::FORMAT_PCM_16);
        tb->connect(s2f0, 0, w0, 0);
        tb->connect(s2f1, 0, w1, 0);
        s0 = s2f0;   // frame_assembler outputs feed into the short_to_float blocks
        s1 = s2f1;
        fprintf(stderr, "writing slot audio to %s and %s\n", p0.c_str(), p1.c_str());
    }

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
    tb->connect(fa, 0, s0, 0);
    tb->connect(fa, 1, s1, 0);

    fprintf(stderr, "decoding %s  offset=%+.0f Hz  %s ...\n",
            iq, offset, dur > 0 ? "(limited)" : "(whole file)");
    tb->run();

    // --- drain the message queue ---
    int counts[12] = {0};
    int csbk_shown = 0, slc_shown = 0, dmr_total = 0;
    while (rx_q->count() > 0) {
        gr::message::sptr m = rx_q->delete_head_nowait();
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
        if (sub == M_DMR_SLOT_CSBK && csbk_shown < 24 && s.size() >= 2) {
            // 80-bit CSBK payload: byte 0 = [LB|PF|CSBKO], byte 1 = FID
            printf("  CSBK  CSBKO=%02x FID=%02x  ",
                   (unsigned char)s[0] & 0x3f, (unsigned char)s[1]);
            for (unsigned char c : s) printf("%02x", c);
            printf("\n");
            csbk_shown++;
        } else if (sub == M_DMR_CACH_SLC && slc_shown < 16) {
            printf("  CACH Short-LC slco=%X  ",
                   s.size() ? ((unsigned char)s[0] & 0xf) : 0);
            for (unsigned char c : s) printf("%02x", c);
            printf("\n");
            slc_shown++;
        }
    }

    printf("\nDMR messages=%d\n", dmr_total);
    for (int i = 0; i < 12; i++)
        if (counts[i])
            printf("  %-16s %d\n", dmr_sub_name(i), counts[i]);
    return 0;
}
