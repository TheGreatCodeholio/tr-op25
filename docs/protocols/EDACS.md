# EDACS

EDACS (Enhanced Digital Access Communications System — GE / Ericsson /
M/A-COM / Harris) — a trunked system with a continuous digital control
channel. The EDACS decoder, added in this fork, decodes the control
channel; EDACS voice is either analog FM or ProVoice (see
[PROVOICE.md](PROVOICE.md)).

## Decoder

`rx_edacs`, selected by `frame_assembler` when `options` begins with
`"edacs"`.

## Modulation

9600-baud 2-level GFSK. The control channel is continuous.

## Frame structure

Each control frame is a 48-bit frame sync followed by 240 data bits. The
240 bits carry **two** 40-bit control messages, each transmitted **three
times** with the middle copy bit-inverted (6 × 40-bit codewords total);
`rx_edacs` majority-votes the copies. Each 40-bit codeword is a
**BCH(40,28)** code (generator `0x1539`) — the decoder corrects errors
and recovers the 28-bit control word. ESK-scrambled systems are
de-scrambled with a fixed mask. The decoder locks to either signal
polarity automatically (EDACS control channels are sometimes received
inverted).

## Messages

See [MESSAGES.md](../MESSAGES.md#edacs--protocol-3): each BCH-checked
28-bit control word is posted as `M_EDACS_MESSAGE` — 4 bytes, big-endian.
`M_EDACS_TIMEOUT` is posted when the control channel is lost.

The decoder delivers the raw 28-bit words; interpreting them — Standard
AFS (Agency / Fleet / Subfleet) addressing vs Extended Addressing,
channel assignments, and so on — is the consuming application's job, the
same model as the SmartNet OSW.

## Status

Added in this fork and validated against an off-air EDACS Standard/AFS
control channel — tens of thousands of messages decoded, talkgroups
cross-checked against a RadioReference dump. The BCH(40,28) decoder is a
clean-room implementation (`lib/edacs_bch.cc`) verified against a known
oracle. Protocol details were derived from public documentation
(RadioReference EDACS Standard) and the dsd-fme project.
