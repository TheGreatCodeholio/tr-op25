# Changes on this branch vs. the original import

`master` was imported from trunk-recorder's `lib/op25_repeater` at commit
`c9969001` (see README). This records what's been pulled in from
trunk-recorder since that import, and what's original to this fork.

## Synced from trunk-recorder (2026-07-19)

Trunk-recorder's own `dev/dcs` branch hasn't moved past `c9969001` for
`lib/op25_repeater`, but two pieces of unmerged work on other
trunk-recorder branches were pulled in here:

- **SmartNet memory leak fix** (from commit `0171f616`, several
  branches) — `frame_assembler_impl.cc`'s work loop unconditionally
  tagged every output slot every cycle; SmartNet never populates
  `output_queue` (it dispatches via `msg_queue` instead), so tags piled
  up on a stalled stream. Skip tag emission when a slot produced
  nothing, and stop treating the `cc == -1` sentinel as a real control
  channel.
- **Vocoder tuning work** (from `upstream/dev/vocoder-improvements`,
  26 commits, still unmerged into trunk-recorder's own `dev/dcs` at the
  time of this sync) — YSF-fullrate IMBE mute/repeat policy on the
  fixed-point vocoder path (mirrors the float decoder's TIA-102.BABA-A
  §7.7-7.8 handling instead of decoding through bad frames), per-call
  reset of the software IMBE decoder and YSF gating state in
  `call_end()`, and a substantial rewrite of `software_imbe_decoder.cc/h`,
  plus related changes in `p25p1_fdma.cc/h`, `p25p1_voice_decode.cc/h`,
  `p25_frame_assembler_impl.cc`, and `mbelib.c`. Pulled in as-is; this
  work was still active tuning upstream and hasn't been independently
  re-validated here beyond a clean build.

## Original to this fork

- **NXDN** re-grafted from `osmocom/op25` (`lib/nxdn.cc/h`,
  `lib/nxdn_const.h`, NXDN frame handling in `rx_sync.cc`, a soft-resync
  fix so a frame-timing slip doesn't drop the protocol lock, 1-bit sync
  error tolerance once locked, `nxdn_gate()` to stop NXDN's short 20-bit
  sync from false-triggering mid-stream).
- Per-call `src_id`/`dst_id`/`cc` and detected-protocol (`get_rx_type()`)
  accessors exposed on `frame_assembler`, so a host can read call
  identifiers without parsing the message queue.
- Fix for P25 voice never reaching the `frame_assembler` output (P25's
  FDMA/TDMA decoders wrote to an internal queue that nothing forwarded
  to the shared output the host block drains).

EDACS, ProVoice, the DMR CSBK/MBC CRC fix, and the `frame_assembler`
backpressure fix live on `feature/edacs-provoice`, not here — see that
branch's own `CHANGES.md`.
