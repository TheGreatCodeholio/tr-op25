// EDACS control-channel decoder for tr-op25.
// See rx_edacs.h for an overview and licensing.

#include "rx_edacs.h"
#include "edacs_bch.h"
#include "op25_msg_types.h"

namespace gr{
    namespace op25_repeater{

        // Majority vote three 40-bit copies of an EDACS message. The middle
        // copy is transmitted bitwise-inverted, so it is un-inverted first.
        static uint64_t edacs_vote(uint64_t a, uint64_t b, uint64_t c) {
            b = (~b) & 0xffffffffffULL;
            uint64_t result = 0;
            for (int i = 0; i < EDACS_MSG_LENGTH; i++) {
                int set = ((a >> i) & 1) + ((b >> i) & 1) + ((c >> i) & 1);
                if (set > 1)
                    result |= (1ULL << i);
            }
            return result & 0xffffffffffULL;
        }

        // constructor
        rx_edacs::rx_edacs(const char * options, log_ts& logger, int debug, int msgq_id, gr::msg_queue::sptr queue) :
            d_debug(debug),
            d_msgq_id(msgq_id),
            d_msg_queue(queue),
            sync_timer(op25_timer(1000000)),
            d_esk_mask(0),
            logts(logger)
        {
            // The frame_assembler options string selects this decoder; an
            // "esk" token additionally enables ESK descrambling, e.g.
            // "edacs" (plain) or "edacs-esk".
            if (options && (strstr(options, "esk") || strstr(options, "ESK")))
                d_esk_mask = EDACS_ESK_MASK;
            sync_reset();
        }

        // destructor
        rx_edacs::~rx_edacs() {
        }

        // symbol receiver and framer
        void rx_edacs::rx_sym(const uint8_t sym) {
            uint8_t bit = sym & 1;
            d_sync_reg = (d_sync_reg << 1) | bit;

            if (sync_timer.expired()) {                             // control channel lost
                d_in_sync = false;
                d_bit_count = 0;
                sync_timeout();
                return;
            }

            if (!d_in_sync) {                                       // hunt for 48-bit frame sync
                if (check_frame_sync(d_sync_reg ^ EDACS_FRAME_SYNC_MAGIC, EDACS_SYNC_THRESHOLD, EDACS_SYNC_LENGTH)) {
                    d_in_sync = true;
                    d_inverted = false;
                    d_bit_count = 0;
                } else if (check_frame_sync(d_sync_reg ^ EDACS_FRAME_SYNC_INV, EDACS_SYNC_THRESHOLD, EDACS_SYNC_LENGTH)) {
                    d_in_sync = true;
                    d_inverted = true;
                    d_bit_count = 0;
                }
                return;
            }

            d_bits[d_bit_count++] = bit;                            // collect 240 data bits
            if (d_bit_count >= EDACS_DATA_LENGTH) {
                process_frame();
                d_in_sync = false;
                d_bit_count = 0;
            }
        }

        // Decode one collected 240-bit data payload.
        void rx_edacs::process_frame() {
            // 240 bits = six 40-bit copies: message A copies {1,2,3}
            // followed by message B copies {4,5,6}, MSB first.
            uint64_t fr[EDACS_MSG_COPIES] = {0};
            for (int c = 0; c < EDACS_MSG_COPIES; c++) {
                for (int i = 0; i < EDACS_MSG_LENGTH; i++) {
                    uint8_t b = d_bits[c * EDACS_MSG_LENGTH + i] ^ (d_inverted ? 1 : 0);
                    fr[c] = (fr[c] << 1) | b;
                }
            }

            handle_message(edacs_vote(fr[0], fr[1], fr[2]), 'A');
            handle_message(edacs_vote(fr[3], fr[4], fr[5]), 'B');
            reset_timer();
        }

        // Validate one voted 40-bit codeword and, if good, post the message.
        void rx_edacs::handle_message(uint64_t codeword40, char tag) {
            uint32_t msg28 = (uint32_t)((codeword40 >> 12) & 0x0fffffffULL);

            if (!edacs_bch_check(codeword40)) {                     // discard frames failing BCH
                if (d_debug >= 10)
                    fprintf(stderr, "%s EDACS msg%c BCH fail (raw 0x%07X)\n", logts.get(d_msgq_id), tag, msg28);
                return;
            }

            // ESK (when configured) descrambles the message after the BCH
            // check, which is computed over the scrambled bits.
            msg28 ^= (d_esk_mask << 20);

            if ((d_msgq_id < 0) && (d_debug >= 10))                 // log only when not trunking
                fprintf(stderr, "%s EDACS msg%c received: 0x%07X\n", logts.get(d_msgq_id), tag, msg28);

            send_msg(msg28);
        }

        // Post a corrected 28-bit message word to the trunking queue.
        void rx_edacs::send_msg(uint32_t msg28) {
            if ((d_msgq_id < 0) || d_msg_queue->full_p())
                return;

            char buf[4];
            buf[0] = (msg28 >> 24) & 0xff;
            buf[1] = (msg28 >> 16) & 0xff;
            buf[2] = (msg28 >>  8) & 0xff;
            buf[3] =  msg28        & 0xff;
            std::string msg_str(buf, 4);

            gr::message::sptr msg = gr::message::make_from_string(msg_str, get_msg_type(PROTOCOL_EDACS, M_EDACS_MESSAGE), (d_msgq_id << 1), logts.get_ts());
            if (!d_msg_queue->full_p())
                d_msg_queue->insert_tail(msg);
        }

        void rx_edacs::sync_reset(void) {
            d_in_sync = false;
            d_inverted = false;
            d_sync_reg = 0;
            d_bit_count = 0;
            reset_timer();
        }

        void rx_edacs::reset_timer(void) {
            sync_timer.reset();
        }

        void rx_edacs::set_debug(int debug) {
            d_debug = debug;
        }

        void rx_edacs::sync_timeout() {
            if ((d_msgq_id >= 0) && (!d_msg_queue->full_p())) {
                std::string m_buf;
                gr::message::sptr msg = gr::message::make_from_string(m_buf, get_msg_type(PROTOCOL_EDACS, M_EDACS_TIMEOUT), (d_msgq_id << 1), logts.get_ts());
                if (!d_msg_queue->full_p())
                    d_msg_queue->insert_tail(msg);
            }
            if (d_debug >= 10) {
                fprintf(stderr, "%s rx_edacs::sync_timeout:\n", logts.get(d_msgq_id));
            }
            reset_timer();
        }

    } // end namespace op25_repeater
} // end namespace gr
