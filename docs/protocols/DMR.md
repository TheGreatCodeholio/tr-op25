# DMR

Digital Mobile Radio (ETSI TS 102 361) — 2-slot TDMA, 12.5 kHz. tr-op25
decodes DMR voice and the trunking control signaling used by conventional
DMR, Capacity Plus, Connect Plus and Tier III systems.

## Modulation

4-level C4FM, 4800 sym/s, 2-slot TDMA (each slot 30 ms). Demod chain:
FM-demod → `fsk4_demod_ff` → `fsk4_slicer_fb` → dibits, decoded by
`rx_sync`.

## Frame structure

Each DMR burst carries two payload half-blocks around a 48-bit centre
that holds either a frame **sync** pattern or **embedded signaling**.
`rx_sync` locks on the DMR base-station / mobile-station sync patterns.
On the base-station side the CACH (Common Announcement Channel) carries
the **Short-LC**.

Elements decoded:

| Element | Meaning |
|---|---|
| CACH Short-LC | channel-status broadcast; `SLCO 0xF` marks a Capacity Plus rest channel |
| Voice LC header / Terminator-with-LC | call start / end, full Link Control |
| CSBK | Control Signaling Block — trunking control |
| MBC | Multi-Block Control — multi-block trunking control |
| PI header | Privacy Indicator (encryption) header |
| Embedded LC / RC / SB | signaling embedded in voice superframes |

## CSBK / MBC CRC validation

CSBK and MBC blocks are BPTC(196,96)-decoded to an 80-bit payload plus a
16-bit CRC. The CRC is **DMR CRC-CCITT** — polynomial `0x1021` in the
classic MSB-first LFSR form (the message bit XORs the register's top bit
to drive feedback; the result is inverted), i.e. `M(x)·x¹⁶ mod G(x)`.

This is **not** the same as `crc16()` in `lib/crc16.h`, which feeds the
message bit into the register LSB and yields `M(x) mod G(x)` — a value
that differs by a factor of x¹⁶. DMR control blocks require the LFSR
form, implemented as `crc_ccitt_dmr()` in `lib/dmr_slot.cc`.

The computed CRC is compared against the received CRC XOR a data-type
mask:

| Block | Mask |
|---|---|
| CSBK | `0xA5A5` |
| MBC header | `0xAAAA` |
| MBC last block (assembled message) | none |

Only blocks passing the check are emitted. Connect Plus (`FID 0x06`) and
Capacity Plus (`FID 0x10`) CSBKs use the same `0xA5A5` CRC. This was
validated against an off-air Capacity Plus capture — all 5962 CSBKs in a
5-minute rest-channel recording passed the corrected check.

## Trunking modes

op25 delivers the raw, CRC-validated CSBK / MBC / CACH blocks;
interpreting the opcodes (channel grants, rest-channel changes) is the
consuming application's job — the same model as P25 TSBKs.

- **Capacity Plus** — roaming "rest channel"; the rest LSN is broadcast
  in the CACH Short-LC (`SLCO 0xF`) and in `CSBKO 0x3E` Channel-Status
  CSBKs (`FID 0x10`).
- **Connect Plus** — `FID 0x06` CSBKs; `decode_csbk` recognises the
  neighbour (`0x0106`) and voice-grant (`0x0606`) opcodes.
- **Tier III** — CSBK and MBC control.

## Messages

See [MESSAGES.md](../MESSAGES.md#dmr--protocol-1) for the message table
and byte layouts. `arg1` carries the timeslot (0/1) in its low bit.

## Status

Mature decoder inherited from upstream. The CSBK/MBC CRC validation was
previously broken (the wrong CRC algorithm) and is fixed and
capture-validated in this fork. Opcode-level interpretation of vendor
CSBKs (e.g. the Capacity Plus `0x3E` Channel Status) is intentionally
left to the consumer.

**Voice decode** — the AMBE+2 voice → 8 kHz PCM path is capture-validated
end-to-end: the Waverly NY CVS Caremark Cap+ capture produced
intelligible voice through the full op25 chain. `tools/dmr_iq_decode.cc`
accepts a `[wav_prefix]` argument which writes `<prefix>_slot0.wav` and
`<prefix>_slot1.wav` for listening verification.
