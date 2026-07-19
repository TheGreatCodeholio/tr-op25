// EDACS BCH(40,28) error-control code — clean-room implementation.
//
// The EDACS control-channel message word is a shortened BCH(40,28,t=2)
// codeword over GF(2^6) built from the primitive polynomial x^6 + x + 1.
// Its generator polynomial is the product of the minimal polynomials of
// alpha^1 and alpha^3:
//
//   g(x) = m1(x) * m3(x)
//        = (x^6 + x + 1) * (x^6 + x^4 + x^2 + x + 1)
//        = x^12 + x^10 + x^8 + x^5 + x^4 + x^3 + 1          (0x1539)
//
// The 40-bit codeword is systematic: bits [39:12] are the 28-bit message
// and bits [11:0] are the 12-bit parity.
//
// This is an independent implementation of the standard systematic BCH
// encoding; no code is taken from any third-party BCH library.
//
// This file is part of tr-op25 and is licensed GPL-3.0-or-later; see the
// LICENSE file.

#ifndef INCLUDED_EDACS_BCH_H
#define INCLUDED_EDACS_BCH_H

#include <stdint.h>

namespace gr {
    namespace op25_repeater {

        // 12-bit BCH parity for a 28-bit message word.
        uint16_t edacs_bch_parity(uint32_t msg28);

        // Full 40-bit systematic codeword: (msg28 << 12) | parity.
        uint64_t edacs_bch_encode(uint32_t msg28);

        // True when a received 40-bit codeword's parity is self-consistent.
        bool edacs_bch_check(uint64_t codeword40);

    } // namespace op25_repeater
} // namespace gr

#endif // INCLUDED_EDACS_BCH_H
