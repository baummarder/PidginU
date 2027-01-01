# Signal

## Upstream compatibility constraint

The official [libsignal](https://github.com/signalapp/libsignal) project exposes its client-facing libraries primarily through Java, Swift, and TypeScript wrappers over Rust. Upstream explicitly says use outside Signal is unsupported, and its JNI/C/Node bridge layers are not stable public APIs. PidginU must not treat raw C FFI symbols as a supported integration contract. A Java or Node bridge would also add a runtime and packaging dependency that must be evaluated across every planned MDR target. See [BACKEND-RESEARCH.md](../BACKEND-RESEARCH.md) before choosing an architecture.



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
