# tr-op25

A maintained fork of the **op25** `op25_repeater` GNU Radio blocks —
the C4FM / CQPSK / 4-FSK digital-radio decoder library behind P25, DMR,
and (here) NXDN.

This fork exists to provide an op25 that **builds on GNU Radio 3.10**
and decodes **NXDN** in addition to P25 and DMR — neither of which is
true of any current upstream op25.

## Why this fork

op25 has fragmented:

- **osmocom/op25** — the original (Max H. Parke, KA1RBI). Decodes
  P25 Phase 1/2, DMR, D-STAR, YSF **and NXDN**, but the codebase is
  GNU Radio 3.8-era (SWIG bindings, `boost::shared_ptr`) and does not
  build on GNU Radio 3.10.
- **boatbod/op25** — a popular fork; same GR-3.8 lineage, **no NXDN**.
- **trunk-recorder's bundled op25** — the one fork ported to build
  cleanly on **GNU Radio 3.10**, but with NXDN removed (P25 + DMR
  only).

`tr-op25` takes the GR-3.10-clean trunk-recorder base and ports the
**NXDN decoder back in** from osmocom/op25 — so a single, modern op25
covers P25, DMR, and NXDN voice (and, over time, trunking).

## Lineage

```
osmocom/op25                     GR 3.8, has NXDN
   └─> trunk-recorder op25        ported to GR 3.10, NXDN removed
          └─> tr-op25             GR 3.10 + NXDN re-grafted   ← this repo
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

Requires GNU Radio ≥ 3.10 (`gnuradio-dev`) and Boost.

Produces `libgnuradio-op25_repeater.so` — SONAME-compatible with
upstream op25, so it is a drop-in for projects that already link it.

## License

GPL-3.0-or-later, inherited from op25. See [LICENSE](LICENSE).

## Credits

- Max H. Parke (KA1RBI) and the OP25 contributors — original op25.
- Graham J. Norbury — DMR and P25 additions.
- The trunk-recorder project (TheGreatCodeholio / robotastic) — the
  GNU Radio 3.10 port this fork builds on.
