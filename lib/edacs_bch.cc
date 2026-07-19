// EDACS BCH(40,28) error-control code — clean-room implementation.
// See edacs_bch.h for the code parameters and licensing.

#include "edacs_bch.h"

namespace gr {
    namespace op25_repeater {

        // g(x) = x^12 + x^10 + x^8 + x^5 + x^4 + x^3 + 1  (degree 12).
        static const uint32_t EDACS_BCH_GEN = 0x1539;

        uint16_t edacs_bch_parity(uint32_t msg28) {
            // Systematic parity is the remainder of (msg28 * x^12) mod g(x),
            // computed by polynomial long division from the high bit down.
            uint64_t reg = (uint64_t)(msg28 & 0x0fffffffUL) << 12;
            for (int bit = 39; bit >= 12; bit--) {
                if (reg & (1ULL << bit))
                    reg ^= (uint64_t)EDACS_BCH_GEN << (bit - 12);
            }
            return (uint16_t)(reg & 0xfffUL);
        }

        uint64_t edacs_bch_encode(uint32_t msg28) {
            msg28 &= 0x0fffffffUL;
            return ((uint64_t)msg28 << 12) | edacs_bch_parity(msg28);
        }

        bool edacs_bch_check(uint64_t codeword40) {
            uint32_t msg28  = (uint32_t)((codeword40 >> 12) & 0x0fffffffULL);
            uint16_t rx_par = (uint16_t)(codeword40 & 0xfffULL);
            return edacs_bch_parity(msg28) == rx_par;
        }

    } // namespace op25_repeater
} // namespace gr
