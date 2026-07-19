# Adding a protocol decoder

This guide describes how to add a new decoder to `tr-op25`, using the
EDACS decoder (`rx_edacs`) as the worked example — it was added in this
fork and is a clean, minimal control-channel decoder.

A decoder is a C++ class implementing the `rx_base` interface. It
receives demodulated symbols one at a time and posts decoded signaling to
a `gr::msg_queue` (and/or PCM audio to the output queue).

## 1. Decide how the decoder is selected

`frame_assembler` picks a decoder from its `options` string
(`lib/frame_assembler_impl.cc`):

- If your signal shares the C4FM symbol stream and has a frame-sync
  pattern, the simplest route is to add it to `rx_sync` — extend the
  `SYNC_MAGIC` table and add a frame handler.
- If it is a distinct signal — a different modulation, or a dedicated
  control channel — add a **new `rx_base` subclass** plus a dispatch
  branch. This is what EDACS and ProVoice do, and is the route covered
  below.

## 2. Write the decoder class

Create `lib/rx_foo.h` and `lib/rx_foo.cc`. The class derives from
`rx_base` (`lib/rx_base.h`) and implements the interface. Most methods
can be empty no-ops — implement only what the protocol needs. `rx_edacs`,
for example, implements `rx_sym`, `sync_reset`, `reset_timer` and
`set_debug`, and stubs the rest:

```cpp
class rx_foo : public rx_base {
public:
    void rx_sym(const uint8_t sym);     // the real work
    void sync_reset(void);
    void reset_timer(void);
    void set_debug(int debug);
    void call_end(void)   { }           // stubbed
    void crypt_reset(void) { }
    /* …remaining rx_base methods stubbed… */
    rx_foo(const char* options, log_ts& logger, int debug,
           int msgq_id, gr::msg_queue::sptr queue);
};
```

`rx_sym()` is the entry point — called once per symbol. A control-channel
decoder typically shifts the symbol into a sync register, detects the
frame sync, accumulates the frame, runs FEC, and posts a message.

To emit a message, build the type with `get_msg_type()` and post to the
queue:

```cpp
gr::message::sptr msg = gr::message::make_from_string(
    body, get_msg_type(PROTOCOL_FOO, M_FOO_MESSAGE),
    d_msgq_id << 1, logts.get_ts());
d_msg_queue->insert_tail(msg);
```

Guard message output with
`if (d_msgq_id < 0 || d_msg_queue->full_p()) return;` — a negative
`msgq_id` means message output is disabled for this receiver.

A *voice* decoder instead pushes decoded PCM into the `output_queue`
reference passed to its constructor — see `rx_provoice`, which takes
`std::array<std::deque<int16_t>,2>& output_queue` and pushes 8 kHz
samples into slot 0.

## 3. Register the message types

In `lib/op25_msg_types.h` add a protocol ID and the message IDs:

```cpp
static const int16_t PROTOCOL_FOO  = 6;     // next free protocol ID
static const int16_t M_FOO_TIMEOUT = -1;
static const int16_t M_FOO_MESSAGE =  0;
```

`get_msg_type(proto, msg)` packs these as `(proto << 16) | (msg & 0xffff)`.
Document the message body layout in [MESSAGES.md](MESSAGES.md).

## 4. Wire it into frame_assembler

In `lib/frame_assembler_impl.cc`, `#include "rx_foo.h"` and add a branch
to the constructor's `options` dispatch:

```cpp
else if (strncasecmp(options, "foo", 3) == 0)
    d_sync = new rx_foo(options, logts, debug, msgq_id, queue);
```

Place it before the final `else` (which falls through to `rx_sync`).

## 5. Add the sources to the build

In `CMakeLists.txt`, add `lib/rx_foo.cc` — and any helper `.cc` files —
to the `OP25_SOURCES` list. The list is explicit, **not** a glob:
standalone test/benchmark utilities also live in `lib/` and must not be
compiled into the library.

## 6. Add a test and a harness

- Add `tests/foo_test.cc` and list `foo_test` in the `OP25_BUILD_TESTS`
  block of `CMakeLists.txt` so it builds and registers with ctest.
- Optionally add `tools/foo_decode.cc` — a harness that feeds a
  demodulated dibit file through the decoder, for validating against
  real captures — and add `foo_decode` to the harness `foreach` in
  `CMakeLists.txt`.

See `tests/edacs_test.cc` and `tools/edacs_decode.cc` for the pattern.
Harness targets need the `GNURADIO_VERSION` compile definition (the
`foreach` already sets it) so the op25 block headers select the correct
`shared_ptr` type.

## Checklist

- [ ] `lib/rx_foo.{h,cc}` — `rx_base` subclass
- [ ] `lib/op25_msg_types.h` — `PROTOCOL_FOO`, `M_FOO_*`
- [ ] `lib/frame_assembler_impl.cc` — dispatch branch + `#include`
- [ ] `CMakeLists.txt` — sources in `OP25_SOURCES`
- [ ] `tests/foo_test.cc` — unit test
- [ ] `docs/MESSAGES.md` + `docs/protocols/FOO.md` — documentation
- [ ] `README.md` — protocol-support table
