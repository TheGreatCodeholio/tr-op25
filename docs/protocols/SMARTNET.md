# SmartNet / SmartZone

Motorola SmartNet and SmartZone — trunked systems with a digital control
channel and (typically) analog FM voice channels. tr-op25 decodes the
control channel; the analog voice channels are handled outside this
library.

## Decoders

- `rx_smartnet` — the control-channel decoder, selected by
  `frame_assembler` when `options` is exactly `"smartnet"`.
- `rx_subchannel` — selected by `options = "subchannel"`; watches the
  low-speed sub-audible data under an analog voice channel solely to
  detect end-of-transmission.

## Modulation

The SmartNet control channel is **2-level FSK at 3600 baud** — not C4FM.
`frame_assembler` feeds `rx_smartnet` one bit per symbol; there is no
dibit / 4-level handling and no vocoder. The demod front end is a simple
FSK discriminator and slicer.

## Frame structure

An 84-symbol frame: an 8-bit sync (`0xAC`) bracketing a 76-bit payload.
Decoding: deinterleave (4×19) → parity-syndrome error correction → an
LFSR CRC check. A validated frame yields an **OSW** (Outbound Signaling
Word) — a 16-bit address, a group/individual flag, and a 10-bit command.
A 1-second timer detects loss of the control-channel carrier.

## Messages

See [MESSAGES.md](../MESSAGES.md#smartnet--protocol-2):

- `M_SMARTNET_OSW` (0) — 5 bytes per CRC-valid OSW.
- `M_SMARTNET_END_PTT` (15) — emitted by `rx_subchannel` at analog
  call-end.
- `M_SMARTNET_TIMEOUT` (−1) — control-channel carrier lost.

As with EDACS, op25 delivers the raw OSW; mapping commands to channel
grants and talkgroups is the consuming application's job.

## Status

Mature, inherited from upstream op25.
