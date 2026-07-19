# Building tr-op25

`tr-op25` builds one shared library, `libgnuradio-op25_repeater.so` — a
GNU Radio 3.10 out-of-tree module. There is no application; the library
is linked by receivers such as trunk-recorder.

## Dependencies

| Dependency | Version | Notes |
|---|---|---|
| GNU Radio | ≥ 3.10 | `gnuradio-dev`; components: runtime, filter, analog, blocks, fft, pmt |
| Boost | recent | `system`, `thread`, `log`, `log_setup` |
| CMake | ≥ 3.16 | |
| C++ compiler | C++17 | |
| Ninja | optional | faster builds (`-G Ninja`) |

GNU Radio **3.10 is required** — the library will not build against
3.8/3.9. The op25 public block headers select `boost::shared_ptr` vs
`std::shared_ptr` from a packed `GNURADIO_VERSION` integer that CMake
computes from the detected GNU Radio version and passes to every target;
any program linking the library that includes those headers must be
compiled with the same `GNURADIO_VERSION` define (the CMake build does
this automatically for the library, tests and harnesses).

## Build

```bash
cmake -S . -B build -G Ninja
cmake --build build
sudo cmake --install build      # optional — installs lib + headers
```

Output: `libgnuradio-op25_repeater.so` (SONAME `.so.0`), ABI/SONAME
compatible with upstream op25, plus the public headers from
`include/op25_repeater/`.

## Build options

| Option | Default | Effect |
|---|---|---|
| `OP25_AMBE_TONES` | `ON` | AMBE tone-frame synthesis in the vocoder |
| `OP25_NID_PARITY_CHECK` | `OFF` | Extra P25 NID parity check |
| `OP25_BUILD_TESTS` | `OFF` | Build the unit tests and capture-validation harnesses |
| `CMAKE_BUILD_TYPE` | `Release` | standard CMake |

Example: `cmake -S . -B build -G Ninja -DOP25_BUILD_TESTS=ON`

## Tests

With `-DOP25_BUILD_TESTS=ON`, two unit tests build and register with
ctest:

```bash
cmake -S . -B build -G Ninja -DOP25_BUILD_TESTS=ON
cmake --build build
ctest --test-dir build
```

- `edacs_test` — EDACS BCH(40,28) decode and AFS message-field tests.
- `provoice_test` — ProVoice frame / de-interleave tests.

## Capture-validation harnesses

`-DOP25_BUILD_TESTS=ON` also builds standalone programs under `build/`
that run real signals through the decoders — used to validate them
against off-air captures. They are not ctest tests.

| Harness | Input | Purpose |
|---|---|---|
| `dmr_iq_decode` | complex IQ file | Runs an IQ capture through the full op25 DMR demod chain (freq-xlate → PLL FM demod → `fsk4_demod` → `fsk4_slicer` → `frame_assembler`) and reports the DMR frames decoded |
| `dmr_decode` | dibit file | Feeds a demodulated DMR dibit stream through `rx_sync` |
| `edacs_decode` | dibit file | Feeds a demodulated EDACS dibit stream through `rx_edacs` |
| `provoice_decode` | dibit file | Feeds a demodulated ProVoice dibit stream through `rx_provoice` |

Example — decode a DMR channel from a 2.4 MS/s IQ capture, offset
+687.5 kHz, first 300 s:

```bash
./build/dmr_iq_decode capture.cfile 687500 300
```

The `tools/` directory also holds Python demodulators and analysis
scripts (`dmr_demod.py`, `edacs_demod.py`, …) used to prepare dibit
files for the `*_decode` harnesses.
