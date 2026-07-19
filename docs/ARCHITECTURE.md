# Architecture

`tr-op25` is a GNU Radio 3.10 out-of-tree (OOT) module — one shared
library of GNU Radio blocks. A receiver application (trunk-recorder, an
op25 app, or a custom flowgraph) wires these blocks into a flowgraph,
feeds them baseband IQ, and consumes decoded audio and signaling.

## Signal flow

```
   IQ samples (complex baseband)
        │
        ▼
  ┌───────────────┐   demodulation: IQ → symbols
  │  demod chain  │   C4FM:  FM-demod → fsk4_demod_ff → fsk4_slicer_fb
  │               │   CQPSK: gardner_cc → costas_loop_cc → slicer
  └───────────────┘
        │  one byte per symbol  (dibit 0–3; bit 0–1 for SmartNet)
        ▼
  ┌───────────────┐   framing + FEC + protocol decode
  │ frame_        │ ─────►  decoded PCM audio  (2× int16 streams)
  │ assembler     │ ─────►  signaling messages (gr::msg_queue)
  └───────────────┘
        │
        ▼
  application: audio sinks, trunking logic
```

Demodulation (IQ → symbols) and decoding (symbols → audio + messages) are
**separate blocks**, so the same decoder works regardless of how the
signal was demodulated.

## Demodulation blocks

Two symbol-recovery chains, both producing a stream of hard symbols (one
byte per symbol):

**C4FM / 4-level FSK** — P25 Phase 1, DMR, NXDN, ProVoice, EDACS:

- `fsk4_demod_ff` — symbol-clock recovery on an FM-discriminated signal;
  outputs one float symbol per baud (nominal levels −3, −1, +1, +3).
- `fsk4_slicer_fb` — slices float symbols to dibits (bytes 0–3).

**CQPSK / LSM** — P25 simulcast / Phase 2:

- `gardner_cc` — Gardner symbol-timing recovery on a complex signal.
- `costas_loop_cc` — carrier recovery.

A typical C4FM front end — used by trunk-recorder's DMR/P25 recorders and
by the `dmr_iq_decode` harness — is:

```
freq_xlating_fir_filter → pll_freqdet_cf (FM demod) → low-pass
   → symbol matched filter → fsk4_demod_ff → fsk4_slicer_fb
```

Other support blocks: `rmsagc_ff` (AGC), `iqfile_source` (IQ file
source), `analog_udp` (analog audio over UDP), `vocoder` /
`ambe_encoder_sb` (IMBE/AMBE codec), and the transmit blocks
`dmr_bs_tx_bb`, `dstar_tx_sb`, `ysf_tx_sb`.

## frame_assembler — the decode dispatch

`frame_assembler` is the main decoder block. (`p25_frame_assembler` is a
separate P25-only block — see below.)

```cpp
frame_assembler::make(const char* options, int debug, int msgq_id,
                      gr::msg_queue::sptr queue, bool soft_vocoder);
```

- **Input** — 1 stream, `sizeof(char)`: one symbol per item.
- **Output** — 2 streams, `sizeof(int16_t)`: decoded PCM audio, one per
  DMR/TDMA slot (single-channel protocols use slot 0).
- **`options`** — selects the decoder (see table below).
- **`queue`** — the `gr::msg_queue` all signaling messages are posted to.
- **`msgq_id`** — identifies this receiver in messages; a value `< 0`
  disables message output.

At construction `frame_assembler` picks one `rx_base` subclass from the
`options` string (`lib/frame_assembler_impl.cc`):

| `options` (case-insensitive) | Decoder class | Protocols |
|---|---|---|
| `smartnet` | `rx_smartnet` | SmartNet / SmartZone control |
| `subchannel` | `rx_subchannel` | Motorola Type II analog subchannel |
| `edacs…` (prefix) | `rx_edacs` | EDACS control channel |
| `provoice…` (prefix) | `rx_provoice` | ProVoice digital voice |
| anything else | `rx_sync` | P25 P1/P2, DMR, NXDN, YSF, D-STAR |

Every input symbol is forwarded to the selected decoder's `rx_sym()`.

## rx_base — the decoder interface

All decoders implement `rx_base` (`lib/rx_base.h`):

```cpp
class rx_base {
    virtual void rx_sym(const uint8_t sym) = 0;   // one symbol in
    virtual void sync_reset(void) = 0;
    virtual void call_end(void) = 0;
    virtual void crypt_reset(void) = 0;
    virtual void crypt_key(uint16_t, uint8_t, const std::vector<uint8_t>&) = 0;
    virtual void reset_timer(void) = 0;
    virtual void set_slot_mask(int) = 0;
    virtual void set_slot_key(int) = 0;
    virtual void set_nac(int) = 0;
    virtual void set_debug(int) = 0;
    virtual void set_xormask(const char*) = 0;
    virtual int  get_src_id(int slot);   // call source, or -1
    virtual int  get_dst_id(int slot);   // call destination, or -1
    virtual int  get_cc(int slot);       // colour code / NAC, or -1
    virtual std::pair<bool,long> get_terminated(int slot);
    virtual int  get_rx_type(void);
    virtual void set_voice_codec_callback(voice_codec_cb_t, void*);
};
```

A decoder consumes symbols via `rx_sym()`, posts signaling to the
`msg_queue`, pushes decoded PCM into the output queue, and exposes the
current call's source / destination / colour-code through the `get_*`
accessors. `frame_assembler` turns those accessors into GNU Radio stream
tags (`src_id`, `grp_id`, `cc`) on the audio output.

Most `rx_base` methods can be empty no-ops — a decoder only implements
what its protocol needs. `rx_edacs`, for instance, implements `rx_sym`,
`sync_reset`, `reset_timer` and `set_debug` and stubs the rest.

## rx_sync — the multi-protocol decoder

`rx_sync` is the default decoder. It is not told the protocol: it watches
the symbol stream for any known frame-sync pattern — P25 Phase 1, P25
Phase 2, DMR (base and mobile), NXDN, YSF, D-STAR — and locks to whichever
it finds. Once locked it dispatches each frame to that protocol's handler.
This is how one block decodes conventional P25 / DMR / NXDN without
configuration.

`rx_smartnet`, `rx_subchannel`, `rx_edacs` and `rx_provoice` are dedicated
single-protocol decoders, selected explicitly because their signals are
not in the `rx_sync` sync-pattern set (or, for SmartNet, are a different
2-level modulation entirely).

## Output: the message queue

Signaling is delivered as `gr::message` objects on the shared
`gr::msg_queue`. Each message carries:

- **type** — `(protocol << 16) | message_id`, built by `get_msg_type()`
  (`lib/op25_msg_types.h`). Protocol IDs: P25 = 0, DMR = 1,
  SmartNet = 2, EDACS = 3, NXDN = 4, ProVoice = 5.
- **arg1** — usually `msgq_id << 1` (DMR adds the slot bit), so the
  consumer knows which receiver / slot a message came from.
- **arg2** — a timestamp.
- **string body** — the protocol payload; layout per message type.

The full catalogue of message types and body layouts is in
[MESSAGES.md](MESSAGES.md).

Decoded audio is delivered out-of-band from the messages — on the two
int16 output streams (and optionally over UDP via `analog_udp`, or
through a `voice_codec_cb` callback for raw codec parameters).

## p25_frame_assembler

`p25_frame_assembler` is a separate, P25-only block predating the unified
`frame_assembler`. It carries its own P25 Phase 1 and Phase 2 decoders
and is what an op25 / trunk-recorder P25 recorder instantiates. It posts
the same P25 messages described in [MESSAGES.md](MESSAGES.md). Code that
only needs P25 may use either block; `frame_assembler` with default
options routes P25 through `rx_sync`.

## Source layout

```
include/op25_repeater/   public GNU Radio block headers
lib/
  frame_assembler_*       the decode-dispatch block
  rx_base.h               decoder interface
  rx_sync.*               multi-protocol decoder (P25 / DMR / NXDN / YSF / D-STAR)
  rx_smartnet.*  rx_subchannel.*  rx_edacs.*  rx_provoice.*   dedicated decoders
  p25*                    P25 Phase 1 / Phase 2 internals
  dmr_*                   DMR internals
  nxdn*                   NXDN internals
  imbe_vocoder/  ambe*  mbelib*  imbe*   voice codecs
  *_const.h               protocol constant tables
  op25_msg_types.h        message type / protocol ID definitions
tools/                   demodulators + capture-validation harnesses
tests/                   unit tests
docs/                    this documentation
```
