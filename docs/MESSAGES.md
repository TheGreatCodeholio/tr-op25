# Message queue wire format

Decoders deliver signaling as `gr::message` objects on the shared
`gr::msg_queue` passed to `frame_assembler` (or `p25_frame_assembler`).
This document specifies every message a consumer can receive.

A `gr::message` has four parts used here:

| Field | Meaning |
|---|---|
| `type()` | `(protocol << 16) \| (message_id & 0xffff)` — see below |
| `arg1()` | source identifier — usually `msgq_id << 1` |
| `arg2()` | timestamp (`logts` millisecond clock) |
| `to_string()` | the message body — protocol payload, byte layout per type |

## The type field

`get_msg_type(proto, msg)` (`lib/op25_msg_types.h`) packs the type as:

```
type = (proto << 16) | (msg & 0xffff)
```

| Protocol | ID | Type high word |
|---|---|---|
| P25 | 0 | `0x0000` |
| DMR | 1 | `0x0001` |
| SmartNet | 2 | `0x0002` |
| EDACS | 3 | `0x0003` |
| NXDN | 4 | `0x0004` |
| ProVoice | 5 | `0x0005` |

Because P25's protocol ID is 0, P25 message types on the wire are simply
the raw message id (a DUID or `M_P25_*` value) — the P25 code largely
passes the raw value without calling `get_msg_type()`. DMR, SmartNet and
EDACS always carry their protocol in the high word.

Message ids may be negative (e.g. timeout = −1); the `& 0xffff` keeps the
packed value addressable.

`arg1` lets a consumer tell receivers apart when many share one queue: it
is `msgq_id << 1`. DMR additionally ORs in the slot number (0/1), so
`arg1 = (msgq_id << 1) | slot`. P25 messages generally carry `arg1 = 0`
(the P25 timeout is the exception).

---

## P25 — protocol 0

P25 message ids are P25 Phase 1 **DUID** values, or the `M_P25_*`
constants. Phase 1 frame messages are posted with the type only.

| Id | Name | Body |
|---|---|---|
| 0 | HDU | 2 bytes: NAC (big-endian) |
| 3 | TDU | 2 bytes: NAC |
| 5 | LDU1 | 2 bytes: NAC — voice frame marker |
| 7 | TSBK | 2 bytes NAC + 10-byte trunking block (see note) |
| 10 | LDU2 | 2 bytes: NAC — voice frame marker |
| 12 | PDU | 2 bytes NAC + `((blocks+1)*12)−4` bytes Multi-Block Trunking data |
| 15 | TDULC | 2 bytes: NAC — terminator with Link Control |
| 16 | `M_P25_MAC_PTT` | `0xFF 0xFF` + MAC PDU bytes (Phase 2 call start) |
| 17 | `M_P25_MAC_END_PTT` | `0xFF 0xFF` + MAC PDU bytes (Phase 2 call end) |
| 18 | `M_P25_MAC_PDU` | 2 bytes colour code + MAC message bytes (Phase 2 signaling) |
| −1 | `M_P25_TIMEOUT` | empty — control-channel carrier lost |
| −3 | `M_P25_JSON_DATA` | a UTF-8 JSON string (see below) |
| 19 | `M_P25_FDMA_LCW` | defined but never emitted in this fork |

**TSBK (id 7)** — the trunking signaling block. Body is `NAC` (2 bytes,
big-endian) followed by the 10-byte de-interleaved, trellis-decoded,
CRC-checked TSBK; the consumer reads opcode / MFID / arguments from those
10 bytes. The P25 decoder also *synthesises* type-7 messages from
voice-frame Link Control — a 12-byte body
`0xFF 0xFF, opcode, 0x00, …fields…` with `opcode = 0x82` (Group Voice
Channel Update) or `0x83` (… Explicit).

**JSON_DATA (id −3)** — a UTF-8 JSON string; the subtype is identified by
its keys or a `"type"` field:
- `{"srcaddr": N, "grpaddr": N}` — group voice channel user.
- `{"encrypted": 0|1, "algid": N, "keyid": N}` — encryption status.
- `{"type": "motorola_alias_p1"|"…_p2", "messages": N, "blocks": {…}}`.
- `{"type": "harris_alias_p1"|"…_p2", "op25_src_id": N, …, "blocks": {…}}`.

P25 voice produces no per-codeword message — LDU1/LDU2/TDU emit only the
2-byte-NAC frame marker; decoded audio leaves on the audio output stream
(or the `voice_codec_cb` callback).

---

## DMR — protocol 1

DMR message types are `0x00010000 | id`. `arg1 = (msgq_id << 1) | slot`,
where `slot` is the DMR timeslot (0 or 1). Each body is the protocol
element packed MSB-first into bytes.

| Id | Name | Body |
|---|---|---|
| 0 | `M_DMR_CACH_SLC` | 4 bytes: `[SLCO][data0][data1][data2]` — CACH Short-LC |
| 2 | `M_DMR_SLOT_PI` | 10 bytes — 80-bit Privacy Indicator header |
| 3 | `M_DMR_SLOT_VLC` | 12 bytes — Voice LC header (full Link Control) |
| 4 | `M_DMR_SLOT_TLC` | 12 bytes — Terminator-with-LC |
| 5 | `M_DMR_SLOT_CSBK` | 10 bytes — 80-bit CSBK payload (CRC-validated) |
| 6 | `M_DMR_SLOT_MBC` | variable — assembled Multi-Block Control message |
| 7 | `M_DMR_SLOT_ELC` | 9 bytes — embedded Link Control |
| 8 | `M_DMR_SLOT_ERC` | 1 byte — embedded Reverse Channel |
| 9 | `M_DMR_SLOT_ESB` | 2 bytes — embedded Short Burst |
| 1 | `M_DMR_CACH_CSBK` | defined; not currently emitted |
| −1 | `M_DMR_TIMEOUT` | empty — sync lost |

**CSBK (id 5)** — 10 bytes = the 80-bit Control Signaling Block packed
MSB-first: `byte0 = [LB(1) | PF(1) | CSBKO(6)]`, `byte1 = FID`,
`bytes 2–9 = CSBK arguments`. Only CSBKs passing the DMR CRC-CCITT check
(mask `0xA5A5`) are emitted; the 16-bit CRC field is not included in the
body. Connect Plus (`FID 0x06`) and Capacity Plus (`FID 0x10`) CSBKs use
the same CRC and are delivered identically.

**CACH Short-LC (id 0)** — 4 bytes. `SLCO` is the Short-LC opcode
(`0x0` null, `0x1` activity update, `0x2` control, `0xF` = Capacity Plus
rest channel); the 3 data bytes are SLCO-specific.

**MBC (id 6)** — the reassembled multi-block control message; length is a
whole number of bytes depending on block count. Its CRC has already been
validated and the trailing CRC stripped.

---

## SmartNet — protocol 2

Types are `0x00020000 | id`. `arg1 = msgq_id << 1`, `arg2 = timestamp`.

| Id | Name | Body |
|---|---|---|
| 0 | `M_SMARTNET_OSW` | 5 bytes — one Outbound Signaling Word |
| 15 | `M_SMARTNET_END_PTT` | empty — analog call end (from `rx_subchannel`) |
| −1 | `M_SMARTNET_TIMEOUT` | empty — control-channel carrier lost |

**OSW (id 0)** — 5 bytes, one CRC-validated Outbound Signaling Word:

| Byte | Field |
|---|---|
| 0 | address, high byte |
| 1 | address, low byte |
| 2 | group flag (0 = individual, 1 = group) |
| 3 | command, high byte (command is 10-bit, so only the low 2 bits) |
| 4 | command, low byte |

---

## EDACS — protocol 3

Types are `0x00030000 | id`. `arg1 = msgq_id << 1`, `arg2 = timestamp`.

| Id | Name | Body |
|---|---|---|
| 0 | `M_EDACS_MESSAGE` | 4 bytes — one control-channel message word |
| −1 | `M_EDACS_TIMEOUT` | empty — control-channel carrier lost |

**MESSAGE (id 0)** — 4 bytes, big-endian, carrying one BCH(40,28)-checked
28-bit control word (the top 4 bits of byte 0 are zero). Standard-AFS vs
Extended-Addressing interpretation is left to the consumer — the same
raw-delivery model as SmartNet OSWs.

---

## NXDN — protocol 4

Types are `0x00040000 | id`. `arg1 = msgq_id << 1`, `arg2 = timestamp`.
Each body is the 8-bit LICH followed by the decoded channel payload — the
channel is identified by the message type, the same protocol-tagged
scheme the other decoders use.

| Id | Name | Body |
|---|---|---|
| 0 | `M_NXDN_CAC` | LICH + decoded CAC (Common Access Channel — control) |
| 1 | `M_NXDN_FACCH` | LICH + decoded FACCH |
| 2 | `M_NXDN_SACCH` | LICH + decoded SACCH (see note) |
| 3 | `M_NXDN_UDCH` | LICH + decoded FACCH2 / User Data Channel |
| −1 | `M_NXDN_TIMEOUT` | empty — NXDN sync lost |

**SACCH (id 2)** — the body is either a single SACCH segment
(`LICH + packed SACCH bytes`) or a reassembled SACCH superframe
(`LICH + RAN byte + 9 bytes`); the two are told apart by length.

The NXDN voice path produces audio only — no message.

> Earlier revisions of this fork emitted NXDN signaling in the legacy
> osmocom scheme (message type `−5`, a `0xAA 0x55`-prefixed body). That
> has been replaced by the protocol-tagged scheme above.

---

## ProVoice — protocol 5

Types are `0x00050000 | id`. `arg1 = msgq_id << 1`, `arg2 = timestamp`.

| Id | Name | Body |
|---|---|---|
| 0 | `M_PROVOICE_VOICE` | 2 bytes — talker logical ID (LID), big-endian |

`M_PROVOICE_VOICE` is posted once per decoded ProVoice frame. Decoded
8 kHz PCM is delivered out-of-band on audio output slot 0; the LID is
also attached to that audio stream as the `src_id` GNU Radio stream tag.
