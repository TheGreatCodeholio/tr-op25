// ProVoice digital-voice decoder for tr-op25.
//
// Decodes EDACS ProVoice (Harris) digital voice — a 9600-baud GFSK
// signal carrying IMBE codewords. After a 32-bit frame sync (standard,
// EA, or conventional variants are all recognised), each ProVoice frame
// carries four interleaved IMBE voice frames; these are de-interleaved
// into mbelib's imbe_fr[7][24] matrix and decoded with the 7100x4400
// IMBE decoder to 8 kHz PCM.
//
// As a standalone voice decoder this works for both trunk-followed
// voice channels and conventional single-channel ProVoice.
//
// This file is part of tr-op25 and is licensed GPL-3.0-or-later; see the
// LICENSE file. The frame structure and de-interleave schedule were
// derived from the lwvmobile/dsd-fme project (ISC).

#ifndef INCLUDED_RX_PROVOICE_H
#define INCLUDED_RX_PROVOICE_H

#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <array>
#include <deque>
#include <gnuradio/msg_queue.h>

#include "check_frame_sync.h"
#include "frame_sync_magics.h"
#include "op25_timer.h"
#include "log_ts.h"
#include "mbelib.h"

#include "rx_base.h"

namespace gr{
    namespace op25_repeater{

        static const int PROVOICE_SYNC_LENGTH    =  32;  // frame sync, bits
        static const int PROVOICE_SYNC_THRESHOLD =   3;  // tolerated sync bit errors
        static const int PROVOICE_FRAME_SYMS     = 736;  // data symbols per frame
        static const int PROVOICE_IMBE_SAMPLES   = 160;  // PCM samples per IMBE frame

        class rx_provoice : public rx_base {
            public:
                void rx_sym(const uint8_t sym);
                void sync_reset(void);
                void reset_timer(void) { };
                void call_end(void) { };
                void crypt_reset(void) { };
                void crypt_key(uint16_t keyid, uint8_t algid, const std::vector<uint8_t> &key) { };
                void set_nac(int nac) { };
                void set_slot_mask(int mask) { };
                void set_slot_key(int mask) { };
                void set_xormask(const char* p) { };
                void set_debug(int debug);
                int get_src_id(int slot) { return (slot == 0) ? d_lid : -1; }
                rx_provoice(const char * options, log_ts& logger, int debug, int msgq_id,
                            gr::msg_queue::sptr queue, std::array<std::deque<int16_t>, 2> &output_queue);
                ~rx_provoice();

            private:
                void decode_frame();
                void fill_imbe_pair(char a[7][24], char b[7][24]);
                void decode_imbe(char imbe_fr[7][24]);
                uint8_t pv_next();
                void send_msg(uint16_t lid);

                int d_debug;
                int d_msgq_id;
                gr::msg_queue::sptr d_msg_queue;
                std::array<std::deque<int16_t>, 2> &output_queue;

                bool d_in_sync;
                bool d_inverted;
                uint64_t d_sync_reg;
                uint8_t d_bits[PROVOICE_FRAME_SYMS];
                int d_bit_count;
                int d_pos;                 // cursor used while de-framing
                int d_lid;                 // logical ID from the most recent frame

                mbe_parms d_cur_mp;
                mbe_parms d_prev_mp;
                mbe_parms d_enh_mp;
                char d_imbe_d[88];

                log_ts& logts;
        };

    } // end namespace op25_repeater
} // end namespace gr
#endif // INCLUDED_RX_PROVOICE_H
