# Signal

This is a built-in libpurple protocol module and is linked into libpurple in
the default PidginU configuration.

The current source is only the native registration/integration shell. It does
not authenticate, send messages, or implement Signal cryptography. A working
implementation must use a maintained libsignal-compatible backend and must
not reimplement the Signal protocol primitives in this PRPL.

Backend status: no supported, stable public C client API is currently provided
by upstream libsignal. Its documented client-facing libraries are Java, Swift,
and TypeScript; the C/FFI bridge is explicitly subject to change and use outside
Signal is unsupported. Do not bind PidginU to undocumented FFI symbols or ship
a home-grown crypto layer.

Before implementation, select and pin a reviewed backend strategy, define its
licensing and update policy, and prove that it supports registration/device
linking, identity and session persistence, message send/receive, attachments,
receipts and key-change events. Then expose that backend behind a narrow adapter
and marshal all libpurple callbacks onto the event loop.
