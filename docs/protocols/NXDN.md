# NXDN

NXDN (NXDN Forum — Icom IDAS, Kenwood NEXEDGE) — a narrowband digital
voice protocol. tr-op25 decodes NXDN voice and passes its signaling
channels through to the message queue.

## Channel rates — NXDN 4800 and NXDN 9600

NXDN has two channel types; they share the same frame and the same
decoder:

| | Channel | Bit rate | Symbol rate |
|---|---|---|---|
| NXDN 4800 | 6.25 kHz | 4800 bit/s | 2400 sym/s |
| NXDN 9600 | 12.5 kHz | 9600 bit/s | 4800 sym/s |

Both use the same 192-symbol NXDN frame. The *only* difference is the
over-the-air symbol rate — a demodulator front-end choice. `rx_sync`'s
NXDN decoder counts symbols, not time, so it is rate-agnostic: a
2400 sym/s front end decodes NXDN 4800, and a 4800 sym/s front end (the
standard C4FM rate, the same one DMR uses) decodes NXDN 9600. There is
no separate "9600 decoder" — dsd-fme, whose NXDN code is itself derived
from op25's `rx_sync`, works the same way.

Both NXDN 4800 and NXDN 9600 are capture-validated — see *Status*.

## Decoder

NXDN has no dedicated class and no `options` keyword — it is handled
inside `rx_sync`, which auto-detects the 20-bit NXDN Frame Sync Word
(FSW). Because op25's C4FM symbol pipeline renders the FSW as `0xECF59`
(rather than the nominal `0xCDF59`), `rx_sync` carries both magic values;
a continuous NXDN control channel locks on the `0xECF59` variant. The
short sync is guarded by a 192-symbol recurrence gate and a 1-bit
error-tolerance, to suppress false locks.

## Demodulation

The same C4FM 4-level pipeline as P25/DMR: FM-demod → `fsk4_demod_ff` →
`fsk4_slicer_fb` → dibits.

## Frame structure

A 192-dibit frame = 10-dibit FSW + 8-dibit LICH + 174-dibit payload. The
LICH (Link Information Channel) classifies each frame — voice first half,
voice second half, FACCH, SACCH, CAC. Signaling channels are de-permuted,
de-punctured, trellis-1/2 Viterbi-decoded and CRC-checked (`lib/nxdn.cc`).

## Voice

NXDN half-rate voice is **AMBE+2 2250 bps** — the same codec variant as
DMR (not P25's IMBE). Voice is decoded to 8 kHz PCM on audio slot 0.

## Messages

The signaling channels — CAC, FACCH, SACCH, FACCH2/UDCH — are posted to
the message queue using the standard protocol-tagged scheme
(`get_msg_type(PROTOCOL_NXDN, …)`), the same as P25 and DMR. Each body is
the 8-bit LICH followed by the decoded channel payload; the channel is
identified by the message type. The NXDN voice path produces audio only.
See [MESSAGES.md](../MESSAGES.md#nxdn--protocol-4).

## Status

Re-grafted from osmocom/op25 (NXDN is absent from the trunk-recorder op25
base this fork started from). Decodes NXDN voice and the signaling
channels. This fork converted the signaling messages from the legacy
osmocom scheme to the standard protocol-tagged scheme, so NXDN trunking
signaling is consumed the same way as P25 TSBKs and DMR CSBKs — op25
delivers the decoded blocks, and the trunk-following logic lives in the
consumer. The NXDN frame decoder is symbol-rate-agnostic and so covers
both NXDN 4800 and NXDN 9600 — the rate is a front-end choice (see
*Channel rates* above). **Both modes are capture-validated** through
`tools/nxdn_iq_decode.cc`, which scales its front end with the symbol
rate (`sym_rate` arg, default 4800):

- NXDN 9600 — a Pennsylvania NEXEDGE 9600 control-channel capture
  (Industrial Electronics 264, sites in Sayre and Monroeton) decoded
  real RCCH CAC frames at sites 004 and 017 via the standard
  4800 sym/s / 12.5 kHz front end. Yield was modest (15–17 frames per
  300 s) — the DMR-tuned deviation constant is a hair low for NXDN's
  wider deviation; tuning is a polish step, not a decoder issue.
- NXDN 4800 — a Mobiletech NEXEDGE 4800 control-channel capture
  (Site 069 Barton, NY) at 2400 sym/s / 6.25 kHz decoded 245 RCCH CACs
  in 300 s — alternating between two distinct RCCH messages.

There is no NXDN voice-encryption handling.
