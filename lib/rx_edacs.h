// EDACS control-channel decoder for tr-op25.
//
// Decodes the EDACS (Standard / Networked) 9600-baud control channel:
// 48-bit frame sync followed by 240 data bits carrying two 40-bit
// messages, each transmitted three times with the middle copy
// bitwise-inverted. After majority voting and a BCH(40,28) check the
// 28-bit message words are posted to the trunking message queue, leaving
// opcode interpretation (Standard AFS vs Extended Addressing) to the
// consumer — the same division of labour as rx_smartnet.
//
// This file is part of tr-op25 and is licensed GPL-3.0-or-later; see the
// LICENSE file. Protocol details were derived from public documentation
// (RadioReference EDACS Standard) and the lwvmobile/dsd-fme project.

#ifndef INCLUDED_RX_EDACS_H
#define INCLUDED_RX_EDACS_H

#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <gnuradio/msg_queue.h>

#include "check_frame_sync.h"
#include "frame_sync_magics.h"
#include "op25_timer.h"
#include "log_ts.h"

#include "rx_base.h"

namespace gr{
    namespace op25_repeater{

        static const int EDACS_SYNC_LENGTH    =  48;  // frame sync, bits
        static const int EDACS_DATA_LENGTH    = 240;  // data payload, bits
        static const int EDACS_MSG_COPIES     =   6;  // 40-bit copies per frame
        static const int EDACS_MSG_LENGTH     =  40;  // codeword length, bits
        static const int EDACS_SYNC_THRESHOLD =   3;  // tolerated sync bit errors
        static const uint32_t EDACS_ESK_MASK  = 0xA0; // ESK descramble mask

        class rx_edacs : public rx_base {
            public:
                void rx_sym(const uint8_t sym);
                void sync_reset(void);
                void reset_timer(void);
                void call_end(void) { };
                void crypt_reset(void) { };
                void crypt_key(uint16_t keyid, uint8_t algid, const std::vector<uint8_t> &key) { };
                void set_nac(int nac) { };
                void set_slot_mask(int mask) { };
                void set_slot_key(int mask) { };
                void set_xormask(const char* p) { };
                void set_debug(int debug);
                rx_edacs(const char * options, log_ts& logger, int debug, int msgq_id, gr::msg_queue::sptr queue);
                ~rx_edacs();

            private:
                void sync_timeout();
                void process_frame();
                void handle_message(uint64_t codeword40, char tag);
                void send_msg(uint32_t msg28);

                int d_debug;
                int d_msgq_id;
                gr::msg_queue::sptr d_msg_queue;

                op25_timer sync_timer;
                bool d_in_sync;
                bool d_inverted;          // true when locked to inverted polarity
                uint64_t d_sync_reg;
                uint8_t d_bits[EDACS_DATA_LENGTH];
                int d_bit_count;
                uint32_t d_esk_mask;      // 0x00, or EDACS_ESK_MASK on ESK systems
                log_ts& logts;
        };

    } // end namespace op25_repeater
} // end namespace gr
#endif // INCLUDED_RX_EDACS_H
