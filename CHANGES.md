# Changes on this branch vs. `master`

This branch (`feature/edacs-provoice`) adds new protocol decoders and fixes
two correctness bugs found while developing them. Everything below is on
top of what `master` already has (NXDN re-grafted, per-call src/dst/cc and
protocol-type accessors on `frame_assembler`).

## New protocols

- **EDACS** — standard/networked control-channel decoding
  (`lib/rx_edacs.cc`, `lib/edacs_bch.cc`). Emits one BCH-corrected
  28-bit control message per `M_EDACS_MESSAGE`; see
  [docs/protocols/EDACS.md](docs/protocols/EDACS.md).
- **ProVoice** — IMBE 7100×4400 digital voice decoding
  (`lib/rx_provoice.cc`, `lib/imbe7100x4400.c`, `lib/imbe7200x4400.c`).
  Covers standard, EA, and conventional sync variants; see
  [docs/protocols/PROVOICE.md](docs/protocols/PROVOICE.md).
- Shared ECC/Golay code the new decoders depend on: `lib/ecc.c`,
  `lib/ecc_const.h`.
- New frame syncs for both in `lib/frame_sync_magics.h`, new protocol
  and message-type IDs in `lib/op25_msg_types.h`
  (`PROTOCOL_EDACS`, `PROTOCOL_PROVOICE`, `M_EDACS_*`, `M_PROVOICE_*`).

## Fixes

- **DMR CSBK/MBC CRC validation** (`lib/dmr_slot.cc`) — CRC checking was
  compiled out (`#if _CRC_CHECK_`, always 0), so a corrupted CSBK/MBC
  block would be accepted and forwarded. Added `crc_ccitt_dmr()`, the
  correct MSB-first CRC-CCITT form DMR CSBK/MBC use per ETSI TS 102
  361-1 B.3.11 (matches dsd-fme's `ComputeCrcCCITT`), and turned
  validation back on for the CSBK, MBC header, and MBC continuation
  paths.
- **`frame_assembler` audio drop under backpressure** (`lib/frame_assembler_impl.cc`)
  — `produce()` was called with the full `output_queue` size regardless
  of `noutput_items`, ignoring GNU Radio backpressure. When a downstream
  block was momentarily slower than the audio rate (e.g. `wavfile_sink`
  doing disk I/O), this overran the output buffer and could crash in
  `general_work`. Output is now bounded by `noutput_items` per call, and
  only the samples actually produced are erased from the queue — any
  remainder is kept and delivered on the next call instead of being
  dropped.

## Also added

- `docs/` — architecture, message wire format, build options, and a
  per-protocol doc for every decoder (added alongside the protocol work,
  not specific to EDACS/ProVoice).
- `tools/` — capture/decode/demod scripts used to develop and
  capture-validate the new decoders (EDACS, ProVoice, DMR, NXDN).
- `tests/edacs_test.cc`, `tests/provoice_test.cc`, and the
  `OP25_BUILD_TESTS` CMake option that wires both up via `ctest`.
