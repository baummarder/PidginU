# Native protocol backend research

This document records the first source-level backend assessment for Escargot/MSNP and Signal. It is intentionally an engineering decision record, not a claim that either service is usable.

## Escargot / MSNP

### Candidate: msn-pecan

Repository: https://github.com/felipec/msn-pecan

The msn-pecan project describes itself as a fork of libpurple's MSN plug-in. Its source is already organized as a libpurple protocol plug-in and contains the major MSN client subsystems (notification, switchboard, address book/contact list, command parsing, sessions, authentication, and optional peer-to-peer/file-transfer code). This makes it a substantially more relevant starting point than writing a new MSNP client from scratch.

The inspected repository snapshot has these properties:

- The latest commit visible in the repository history is dated 2012-10-13.
- Its README lists MSNP18 support as a future plan, not as a completed feature.
- Its Makefile builds a separate `libmsn-pecan` plug-in against the installed libpurple API and GIO; it is not already a built-in module for this PidginU tree.
- The repository's COPYING file is GNU GPL version 2. That is a potentially compatible license basis for a GPL-2.0-or-later codebase, but every imported file and its copyright/license notices must still be audited.
- Its TODO file itself records unfinished modularization, parser/buffer testing, and unit-test work.

### Decision

Treat msn-pecan as a **porting candidate and protocol reference**, not as a drop-in dependency and not as production-ready code.

Before importing code:

1. Confirm PidginU's exact project license and compatibility with the source files to be reused.
2. Audit the full source tree, authorship, notices, bundled third-party components, and any conditional features (including peer-to-peer/file-transfer code).
3. Identify the exact libpurple API differences between the msn-pecan target and this PidginU/libpurple revision.
4. Start with the minimum text-messaging path: connection/authentication, notification session, contact synchronization, presence, switchboard creation, incoming/outgoing text messages, disconnect and reconnect.
5. Keep optional P2P, file transfer, voice/video, winks, and legacy media features out of the first integration milestone.
6. Verify Escargot's supported MSNP versions against the actual implementation; do not infer MSNP18 support from the service's server support alone.
7. Add deterministic parser/command tests before network interoperability tests.
8. Preserve upstream attribution and document the exact upstream commit used for the port.

No msn-pecan source has been copied into PidginU as part of this research step.

## Signal

Official upstream: https://github.com/signalapp/libsignal

The upstream README describes libsignal as the implementation used by Signal's own clients and server. The supported client-facing libraries are Java, Swift, and TypeScript, backed by Rust. The upstream project explicitly says use outside Signal is unsupported and that the JNI, C/FFI, and Node bridge layers are subject to change without notice.

### Consequences for PidginU

- Calling undocumented C/FFI bridge symbols directly from this C application is not an acceptable production integration.
- A Java/JNI helper process or embedded JVM would add a runtime and deployment dependency and needs a platform-by-platform packaging assessment.
- A Node helper would add a Node runtime and IPC boundary, and the Node bridge is also not a stable public API.
- A Swift-only route would not cover Windows or Linux.
- None of these approaches should be selected until the team has a prototype that proves linked-device provisioning, identity/session persistence, message send/receive, attachments, receipts, and key-change handling.

### Decision

Do not implement Signal cryptography in PidginU and do not bind production code to undocumented FFI symbols. Keep the current PRPL as an explicitly non-functional registration shell until a supported integration route is demonstrated. Any prototype must use disposable test accounts and must never log message plaintext, QR/link payloads, identity keys, session secrets, or authentication tokens.

## Current milestone status

| Area | Result |
| --- | --- |
| Escargot research | msn-pecan identified as a potentially useful, but very old, porting candidate |
| Escargot implementation | Not started; no source imported |
| Signal research | Official libsignal client API and bridge stability limitations confirmed |
| Signal implementation | Blocked on a supportable backend architecture |
| Security review | Required before either service can be called production-ready |

## References

- msn-pecan source and history: https://github.com/felipec/msn-pecan
- Signal libsignal README: https://github.com/signalapp/libsignal
- Signal libsignal bridge overview: https://github.com/signalapp/libsignal/tree/main/rust/bridge
