// ProVoice digital-voice decoder for tr-op25.
// See rx_provoice.h for an overview and licensing.

#include "rx_provoice.h"
#include "provoice_const.h"
#include "op25_msg_types.h"

namespace gr{
    namespace op25_repeater{

        // ProVoice 32-bit frame syncs. Each is paired with the inverted-
        // polarity variant so the decoder locks regardless of slicer
        // polarity. Standard and EA tag trunked voice channels;
        // conventional tags single-channel ProVoice.
        struct pv_sync { uint64_t magic; bool inverted; };
        static const pv_sync PV_SYNCS[] = {
            { PROVOICE_SYNC_MAGIC,      false },
            { PROVOICE_SYNC_INV,        true  },
            { PROVOICE_EA_SYNC_MAGIC,   false },
            { PROVOICE_EA_SYNC_INV,     true  },
            { PROVOICE_CONV_SYNC_MAGIC, false },
            { PROVOICE_CONV_SYNC_INV,   true  },
        };
        static const int PV_N_SYNCS = sizeof(PV_SYNCS) / sizeof(PV_SYNCS[0]);

        // constructor
        rx_provoice::rx_provoice(const char * options, log_ts& logger, int debug, int msgq_id,
                                 gr::msg_queue::sptr queue, std::array<std::deque<int16_t>, 2> &_output_queue) :
            d_debug(debug),
            d_msgq_id(msgq_id),
            d_msg_queue(queue),
            output_queue(_output_queue),
            logts(logger)
        {
            sync_reset();
        }

        // destructor
        rx_provoice::~rx_provoice() {
        }

        // symbol receiver and framer
        void rx_provoice::rx_sym(const uint8_t sym) {
            uint8_t bit = sym & 1;
            d_sync_reg = (d_sync_reg << 1) | bit;

            if (!d_in_sync) {                                       // hunt for a 32-bit ProVoice sync
                for (int i = 0; i < PV_N_SYNCS; i++) {
                    if (check_frame_sync(d_sync_reg ^ PV_SYNCS[i].magic, PROVOICE_SYNC_THRESHOLD, PROVOICE_SYNC_LENGTH)) {
                        d_in_sync = true;
                        d_inverted = PV_SYNCS[i].inverted;
                        d_bit_count = 0;
                        break;
                    }
                }
                return;
            }

            d_bits[d_bit_count++] = bit;                            // collect one ProVoice frame
            if (d_bit_count >= PROVOICE_FRAME_SYMS) {
                decode_frame();
                d_in_sync = false;
                d_bit_count = 0;
            }
        }

        // Next de-framing bit, corrected for slicer polarity.
        uint8_t rx_provoice::pv_next() {
            uint8_t b = d_bits[d_pos++] & 1;
            return d_inverted ? (b ^ 1) : b;
        }

        // De-interleave one pair of IMBE frames into mbelib imbe_fr[7][24]
        // matrices, following dsd-fme's ProVoice bit schedule. The two
        // frames share each group of pW/pX positions; a 2-symbol spacer
        // splits the first message's group at index 66.
        void rx_provoice::fill_imbe_pair(char a[7][24], char b[7][24]) {
            memset(a, 0, sizeof(char) * 7 * 24);
            memset(b, 0, sizeof(char) * 7 * 24);
            int wi = 0;

            for (int i = 0; i < 11; i++) {                          // first half: 11 groups of 6+6
                for (int j = 0; j < 6; j++) a[pW[wi+j]][pX[wi+j]] = pv_next();
                for (int j = 0; j < 6; j++) b[pW[wi+j]][pX[wi+j]] = pv_next();
                wi += 6;
            }

            for (int j = 0; j < 6; j++) a[pW[wi+j]][pX[wi+j]] = pv_next();
            for (int j = 0; j < 4; j++) b[pW[wi+j]][pX[wi+j]] = pv_next();
            d_pos += 2;                                             // 2-symbol spacer
            for (int j = 4; j < 6; j++) b[pW[wi+j]][pX[wi+j]] = pv_next();
            wi += 6;

            for (int i = 0; i < 3; i++) {                           // second half: 3 groups of 6+6
                for (int j = 0; j < 6; j++) a[pW[wi+j]][pX[wi+j]] = pv_next();
                for (int j = 0; j < 6; j++) b[pW[wi+j]][pX[wi+j]] = pv_next();
                wi += 6;
            }

            for (int j = 0; j < 5; j++) a[pW[wi+j]][pX[wi+j]] = pv_next();
            for (int j = 0; j < 5; j++) b[pW[wi+j]][pX[wi+j]] = pv_next();
            wi += 5;

            for (int i = 0; i < 7; i++) {                           // 7 groups of 6+6
                for (int j = 0; j < 6; j++) a[pW[wi+j]][pX[wi+j]] = pv_next();
                for (int j = 0; j < 6; j++) b[pW[wi+j]][pX[wi+j]] = pv_next();
                wi += 6;
            }

            for (int j = 0; j < 5; j++) a[pW[wi+j]][pX[wi+j]] = pv_next();
            for (int j = 0; j < 5; j++) b[pW[wi+j]][pX[wi+j]] = pv_next();
            wi += 5;
        }

        // Decode one IMBE frame to PCM and queue it for output.
        void rx_provoice::decode_imbe(char imbe_fr[7][24]) {
            int16_t audio[PROVOICE_IMBE_SAMPLES];
            int errs = 0, errs2 = 0;
            char err_str[64];

            mbe_processImbe7100x4400Frame(audio, &errs, &errs2, err_str, imbe_fr, d_imbe_d,
                                          &d_cur_mp, &d_prev_mp, &d_enh_mp, 3);

            for (int i = 0; i < PROVOICE_IMBE_SAMPLES; i++)
                output_queue[0].push_back(audio[i]);
        }

        // Decode one collected ProVoice frame: four IMBE voice frames.
        void rx_provoice::decode_frame() {
            d_pos = 0;

            uint8_t init[144];                                      // N64 + LID16 + secondary64
            for (int i = 0; i < 144; i++)
                init[i] = pv_next();
            d_lid = 0;
            for (int i = 0; i < 16; i++)
                d_lid = (d_lid << 1) | init[64 + i];

            char fr1[7][24], fr2[7][24];
            fill_imbe_pair(fr1, fr2);                               // IMBE voice frames 1 & 2
            decode_imbe(fr1);
            decode_imbe(fr2);

            d_pos += 2 + 16;                                        // spacer + 2175 marker

            char fr3[7][24], fr4[7][24];
            fill_imbe_pair(fr3, fr4);                               // IMBE voice frames 3 & 4
            decode_imbe(fr3);
            decode_imbe(fr4);

            d_pos += 2;                                             // trailing spacer

            if (d_debug >= 10)
                fprintf(stderr, "%s PROVOICE frame: LID %d%s\n", logts.get(d_msgq_id),
                        d_lid, d_inverted ? " (inv)" : "");

            send_msg(d_lid);
        }

        // Post the talker's logical ID (LID) for this frame to the message
        // queue — protocol-tagged like the P25 / DMR / EDACS decoders.
        void rx_provoice::send_msg(uint16_t lid) {
            if (d_msgq_id < 0 || d_msg_queue->full_p())
                return;
            std::string body(2, 0);
            body[0] = (lid >> 8) & 0xff;
            body[1] =  lid       & 0xff;
            gr::message::sptr msg = gr::message::make_from_string(body,
                get_msg_type(PROTOCOL_PROVOICE, M_PROVOICE_VOICE),
                d_msgq_id << 1, logts.get_ts());
            d_msg_queue->insert_tail(msg);
        }

        void rx_provoice::sync_reset(void) {
            d_in_sync = false;
            d_inverted = false;
            d_sync_reg = 0;
            d_bit_count = 0;
            d_pos = 0;
            d_lid = 0;
            mbe_initMbeParms(&d_cur_mp, &d_prev_mp, &d_enh_mp);
        }

        void rx_provoice::set_debug(int debug) {
            d_debug = debug;
        }

    } // end namespace op25_repeater
} // end namespace gr
