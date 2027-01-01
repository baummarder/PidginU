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
| Escargot implementation | Built-in libpurple PRPL with proxy-aware TCP transport, MSNP12 Passport exchange and bounded XFR NS redirects, authenticated Notification session, SYN roster sync, basic forward-list presence, CHL/QRY challenge response, CHG status, PNG/QNG keepalive, outgoing/incoming one-to-one Switchboard flows, and text MSG send/receive; Windows MinGW full build passed; live Passport authentication and Notification Server online handshake verified on 2027-01-01; roster/presence and Switchboard messaging still unverified |
| Signal research | Official libsignal client API and bridge stability limitations confirmed |
| Signal implementation | Blocked on a supportable backend architecture |
| Security review | Required before either service can be called production-ready |

## References

- msn-pecan source and history: https://github.com/felipec/msn-pecan
- Signal libsignal README: https://github.com/signalapp/libsignal
- Signal libsignal bridge overview: https://github.com/signalapp/libsignal/tree/main/rust/bridge

## Deeper msn-pecan source audit

Inspected upstream snapshot: `felipec/msn-pecan` commit `43d8e2ba85c37f98d527ac49b3bc6817ccde946c` (2012-10-13).

### Findings that affect a direct port

- The plug-in's notification connection opens with `VER MSNP12`; this is not evidence of MSNP18 support.
- Its Nexus authentication implementation uses the legacy Passport 1.4 HTTP flow and expects Passport URL/challenge fields. This must be checked against Escargot's current authentication behavior before any reuse.
- The upstream build is a standalone Makefile that produces a separate `libmsn-pecan` shared plug-in and links against libpurple plus GIO. PidginU now has its own dynamically loaded Escargot PRPL with Autotools and MinGW build definitions; the upstream build files still cannot simply be dropped into the existing build.
- The source is not a small adapter: it includes its own command parser, stream/network layer, notification and switchboard sessions, contact/address-book model, authentication, synchronization, and optional P2P/media/file-transfer components.
- Its own TODO list calls out unfinished parser/buffer testing, unit-test modularization, and remaining standalone-library work.
- The current PidginU branch is based on libpurple 2.14.14. The upstream MSN code has compatibility branches for historical libpurple API versions, but that does not establish that it compiles cleanly against this exact tree.

### Port decision

Do not bulk-copy the upstream tree yet. A safe first port should be a deliberately reduced text-only subset, with P2P, file transfer, voice/video, legacy emoticons and other optional media paths disabled. Before code import, create a compatibility patch/prototype and prove it builds against PidginU's headers and Windows toolchain. Then add parser unit tests and test the protocol negotiation/authentication against a controlled Escargot test environment.

The old Passport 1.4 flow is a specific blocker: if the target server no longer accepts it, porting the old plug-in unchanged will not produce a working login. Resolve this before spending effort adapting the remaining PRPL callbacks.

## Cross-platform updater requirement (MDR planning)

The updater is a separate application-delivery component and must not be coupled to the Windows-only updater currently present in the repository.

Target behavior for later MDR work:

- Windows x86 and Windows ARM: signed/verified release metadata and platform-specific packages.
- Debian and Arch Linux: package-manager-native update paths should be preferred; AppImage can use a separate self-update mechanism where appropriate.
- macOS Intel and Apple Silicon: signed/notarized application updates with architecture- and minimum-OS-specific artifacts.

Linux and macOS must receive first-class update support, but their update mechanisms should respect platform conventions rather than forcing the Windows installer model onto every platform. A shared, signed release manifest can describe version, channel, platform, architecture, minimum OS, artifact URL, size, and cryptographic digest. Each platform frontend should validate that manifest and delegate installation to its native package/update mechanism.

No cross-platform updater implementation is included in this protocol-backend milestone.


### Concrete port map for the first Escargot implementation

The upstream source tree was enumerated and the relevant files inspected. The first
port must bring over the protocol engine as a coherent unit; copying only
`nexus.c` would leave it without the notification command processor, session
objects, and stream layer.

| Upstream component | Responsibility | First-port decision |
| --- | --- | --- |
| `msn.c` | libpurple PRPL callbacks and account integration | Use as a callback reference; PidginU registers its implementation as a built-in PRPL |
| `notification.c` | Notification-server session and VER/USR/SYN flow | Reference only; a reduced native state machine now exists |
| `nexus.c`, `pn_auth.c` | Passport/TWN challenge and ticket retrieval | Reference only; current NINA endpoint path still needs live verification |
| `cmd/*` | MSNP command framing, parsing, transactions | Reduced CRLF parser and transaction handling implemented; parser tests remain |
| `io/pn_stream.c`, `io/pn_node.c`, `io/pn_cmd_server.c`, `io/pn_ssl_conn.c` | Async transport and TLS | Replaced by libpurple proxy/TLS APIs and a bounded socket queue |
| `session.c`, `session_private.h` | Session lifetime and state | Reduced connection-owned state implemented |
| `ab/*`, `sync.c` | Address-book and contact synchronization | Basic SYN/LSG/LST forward-list import implemented; roster mutations and full list semantics remain |
| `switchboard.c`, `page.c` | Conversation sessions and text messages | Text-only milestone |
| `cvr/*`, `ext/libsiren/*`, `ext/libmspack/*` | P2P, media, file-transfer and legacy payload support | Excluded from initial port |

The first engineering gate now includes Passport authentication and a reduced
authenticated Notification session:

1. **Transport/protocol gate (implemented; Passport/Notification Server login now live-tested):** connect
   through libpurple's proxy layer, queue non-blocking writes, buffer fragmented
   input, frame bounded CRLF lines, negotiate MSNP12 with VER, send CVR, and
   send the initial USR TWN identity request. Raw server lines are not logged.
2. **Passport gate (implemented; Passport/Notification Server login now live-tested):** use libpurple's TLS
   API to request a Passport ticket from the Escargot/NINA `/login` endpoint,
   parse the `from-PP` response header, and submit the final USR ticket.
   Passwords and temporary ticket buffers are not logged and are cleared
   before release.
3. **Notification-session gate (login/online handshake live-tested; roster details still need validation):** after
   final USR OK, request a full MSNP12 SYN, parse group/contact records,
   materialize forward-list buddies, apply initial and live presence updates,
   send initial CHG NLN, answer CHL with QRY, and service PNG/QNG keepalives.
4. **Messaging gate (implemented, not yet live-tested):** Switchboard redirection,
   authentication, incoming invitations, and outgoing/incoming text payloads
   are implemented. Reconnect behavior remains outstanding.

A full Windows MinGW build passed, and a live Passport login plus Notification Server online handshake succeeded on 2027-01-01. Non-empty roster/presence behavior and Switchboard messaging still require live validation. Autotools/Unix-like builds also remain outstanding.

### License and provenance gate

The inspected upstream repository declares GPL-2.0. Before copying any
implementation files, preserve their individual copyright headers and GPL
notices, include the upstream COPYING text where required, and record the
exact source commit. Do not copy optional third-party directories into the
initial text-only port. The target PidginU license must be checked against the
exact upstream file set before the first source import.
