# ProVoice

ProVoice — the Harris / M/A-COM digital voice codec used on EDACS (and
on conventional channels). The ProVoice decoder, added in this fork, is a
standalone digital-voice decoder usable for both trunk-followed voice
channels and conventional single-channel ProVoice.

## Decoder

`rx_provoice`, selected by `frame_assembler` when `options` begins with
`"provoice"`.

## Modulation

9600-baud GFSK carrying IMBE voice codewords.

## Frame structure

A 32-bit frame sync (standard, EA and conventional variants are all
recognised) followed by the frame payload. Each ProVoice frame carries
**four** interleaved IMBE voice frames; `rx_provoice` de-interleaves them
into mbelib's `imbe_fr[7][24]` matrix and decodes them with the
**IMBE 7100×4400** decoder to 8 kHz PCM. This is a different IMBE variant
from P25's 7200×4400 — ProVoice needs its own decoder, included as
`lib/imbe7100x4400.c`. Both signal polarities are handled.

## Output

Decoded 8 kHz PCM is pushed to audio output slot 0. The talker's 16-bit
logical ID (LID) recovered from each frame is delivered two ways: as an
`M_PROVOICE_VOICE` message on the queue — protocol-tagged like the other
decoders, see [MESSAGES.md](../MESSAGES.md#provoice--protocol-5) — and as
the `src_id` GNU Radio stream tag on the audio output.

## Status

Added in this fork. Built and unit-tested (frame and de-interleave
tests); field validation against an off-air ProVoice capture is still
pending. The frame structure and de-interleave schedule were derived from
the dsd-fme project.
