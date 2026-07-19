# tr-op25

A maintained fork of **op25** — the `op25_repeater` GNU Radio block
library that decodes P25, DMR, NXDN, SmartNet, EDACS and ProVoice
digital radio — rebased on **GNU Radio 3.10**.

## What it is

`tr-op25` is a GNU Radio 3.10 out-of-tree (OOT) module. It builds one
shared library, `libgnuradio-op25_repeater.so`, providing the GNU Radio
blocks that demodulate and decode several land-mobile-radio protocols.
It is the decode engine behind trunk-recorder and op25-style receivers —
this fork is consumed as a library, it is not an application.

## Protocol support

| Protocol | Capability | Status |
|---|---|---|
| P25 Phase 1 (FDMA) | Voice + trunking (TSBK, LCW) | Mature (inherited) |
| P25 Phase 2 (TDMA) | Voice + trunking (MAC) | Mature (inherited) |
| DMR | Voice + trunking (CSBK, MBC, CACH Short-LC) | Mature; CSBK/MBC CRC fixed & validated; **AMBE+2 voice decode end-to-end capture-validated** |
| NXDN | Voice + signaling (NXDN 4800 & 9600) | Re-grafted from osmocom; signaling integrated this fork; **both modes capture-validated** (RCCH CAC) |
| SmartNet / SmartZone | Trunking control (OSW) | Mature (inherited) |
| EDACS | Standard / Networked control channel | Added in this fork, capture-validated |
| ProVoice | Digital voice (IMBE 7100×4400) | Added in this fork |
| D-STAR / YSF / DMR-BS | Transmit / encode blocks only | Inherited; not decoders |

"Trunking" here means op25 decodes and delivers the control-channel
*signaling messages*; the trunk-following logic — which channel to tune —
lives in the consuming application, the same division of labour as P25.

## Documentation

| Document | Contents |
|---|---|
| [docs/BUILD.md](docs/BUILD.md) | Dependencies, CMake build, options, tests |
| [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) | GR blocks, demod chains, the decoder dispatch |
| [docs/MESSAGES.md](docs/MESSAGES.md) | `msg_queue` wire format — every message and its byte layout |
| [docs/ADDING_A_PROTOCOL.md](docs/ADDING_A_PROTOCOL.md) | How to add a new decoder |
| [docs/protocols/P25.md](docs/protocols/P25.md) | P25 Phase 1 & Phase 2 |
| [docs/protocols/DMR.md](docs/protocols/DMR.md) | DMR conventional & trunking |
| [docs/protocols/NXDN.md](docs/protocols/NXDN.md) | NXDN |
| [docs/protocols/SMARTNET.md](docs/protocols/SMARTNET.md) | SmartNet / SmartZone |
| [docs/protocols/EDACS.md](docs/protocols/EDACS.md) | EDACS |
| [docs/protocols/PROVOICE.md](docs/protocols/PROVOICE.md) | ProVoice |

## Why this fork

op25 has fragmented:

- **osmocom/op25** — the original (Max H. Parke, KA1RBI). Decodes
  P25 Phase 1/2, DMR, D-STAR, YSF **and NXDN**, but the codebase is
  GNU Radio 3.8-era (SWIG bindings, `boost::shared_ptr`) and does not
  build on GNU Radio 3.10.
- **boatbod/op25** — a popular fork; same GR-3.8 lineage, **no NXDN**.
- **trunk-recorder's bundled op25** — the one fork ported to build
  cleanly on **GNU Radio 3.10**, but with NXDN removed (P25 + DMR only).

`tr-op25` takes the GR-3.10-clean trunk-recorder base, ports the **NXDN**
decoder back in from osmocom/op25, and adds new **EDACS** and **ProVoice**
decoders — so a single, modern op25 covers P25, DMR, NXDN, SmartNet,
EDACS and ProVoice.

## Lineage

```
osmocom/op25                     GR 3.8, has NXDN
   └─> trunk-recorder op25        ported to GR 3.10, NXDN removed
          └─> tr-op25             GR 3.10 + NXDN re-grafted + EDACS + ProVoice
```

Initial import: trunk-recorder `lib/op25_repeater`, taken from
`TheGreatCodeholio/trunk-recorder` at commit
`c9969001bda6219c8f2b3fcc5b02a3c01a8569ed`
(repo HEAD `768903c56e5c6d5e40dcc2533bbffc9606518ecd`).
NXDN decode ported from `osmocom/op25`.

## Build

```bash
cmake -S . -B build -G Ninja
cmake --build build
sudo cmake --install build      # optional
```

Requires GNU Radio ≥ 3.10 (`gnuradio-dev`) and Boost. Produces
`libgnuradio-op25_repeater.so` — SONAME-compatible with upstream op25,
so it is a drop-in for projects that already link it. See
[docs/BUILD.md](docs/BUILD.md) for full details.

## License

GPL-3.0-or-later, inherited from op25. See [LICENSE](LICENSE).

## Credits

- Max H. Parke (KA1RBI) and the OP25 contributors — original op25.
- Graham J. Norbury — DMR and P25 decoder work.
- The trunk-recorder project (TheGreatCodeholio / robotastic) — the
  GNU Radio 3.10 port this fork builds on.
- lwvmobile / dsd-fme — protocol reference for the EDACS and ProVoice
  decoders.
