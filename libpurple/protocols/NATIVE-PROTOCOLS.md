# PidginU native protocol integration

Escargot, Signal and SIP SIMPLE are registered as built-in libpurple protocol
implementations. Their source files are compiled into `libpurple` and their
initializers are called by `purple_core_init()`; they are not installed as
separate protocol DLLs or shared objects.

## Account setup in PidginU

The Escargot and Signal entries expose account configuration fields in the
normal PidginU account manager. Users can create and save account profiles
before the network backends are complete.

### Escargot

- **Username:** the Escargot account username.
- **Password:** the account password (standard libpurple password field).
- **Server:** defaults to `ds.escargot.nina.chat`; can be overridden.
- **Server port:** defaults to `1863`.

The native MSNP12 path now includes Passport authentication, notification-server
redirects, roster synchronization, basic presence, and outgoing/incoming
one-to-one Switchboard text messaging. It remains experimental: a full Windows MinGW build passed, and a live Passport login plus initial Notification Server online handshake succeeded on 2027-01-01. Non-empty roster, presence changes, and Switchboard messaging still need live validation.

### Signal

- **Username:** the Signal phone number, preferably in international E.164
  format (for example, `+...`).
- **Device name:** defaults to `PidginU`.
- **Link as a secondary device:** enabled by default.

Signal does not use a normal account password in this integration. The intended
setup flow is device linking, not password login. The UI fields are saved, but
QR/device linking, registration, secure identity/session storage and network
messaging are not implemented yet.

## Current implementation state

The account-manager entries and built-in registration are implemented. Escargot has a substantial native MSNP12 implementation; live Passport authentication and initial online status are verified, but it remains experimental and is not production-ready. Signal remains a non-functional registration shell. The protocol icons are provided as scalable SVG assets and included by the pixmap build manifests. Icon visibility depends on rebuilding and installing the pixmap resources alongside PidginU.


| Protocol | Native integration | Network implementation |
| --- | --- | --- |
| SIP SIMPLE | Existing `protocols/simple` implementation is compiled into libpurple | Existing SIP SIMPLE implementation |
| Escargot | Built-in PRPL, compiled into libpurple | MSNP12 Passport and Notification Server login/online handshake verified; non-empty roster, presence updates and Switchboard messaging pending |
| Signal | Built-in PRPL registration and account settings | Not implemented yet |

See [BACKEND-RESEARCH.md](BACKEND-RESEARCH.md) for the source-level assessment of the msn-pecan MSNP candidate and the current libsignal integration constraints.

## Backend requirements

### Escargot implementation status and remaining work

The built-in PRPL currently implements MSNP12 negotiation, NINA Passport authentication, bounded notification-server redirects, SYN roster sync, basic presence, challenge/keepalive handling, and one-to-one Switchboard send/receive paths (including incoming RNG invitations). It currently supports one active peer session and only materializes forward-list contacts in their first group. Roster mutations, richer presence, reconnects, multi-session support, and deterministic protocol tests remain outstanding.

The Windows MinGW build and live Passport/Notification Server login passed on 2027-01-01. Remaining release blockers include an Autotools and Unix-like build, non-empty roster/presence verification, and verified outgoing/incoming Switchboard message exchange. Do not mark the service production-ready until these flows pass.

### Signal implementation plan

1. Evaluate maintained libsignal-compatible backends, supported language bindings, licensing, platform availability, and maintenance status.
2. Prototype the backend boundary outside the libpurple PRPL before adding dependencies to the main build.
3. Specify secure storage for identity keys, registration state, and session records; define backup, migration, and deletion behavior.
4. Implement linked-device provisioning, message transport, attachments, delivery/read receipts, contact discovery, and key-change handling only after the backend passes a security and compatibility review.
5. Never log plaintext messages, secret keys, QR payloads, or authentication tokens.


Escargot is an MSN Messenger revival service. Its server implementation documents
MSNP2 through MSNP18 support; the PidginU client still needs an MSNP client
implementation and compatibility testing against the target Escargot server.
The correct route is to port/adapt a compatible libpurple MSN implementation,
then test the actual login, notification, switchboard, contact-sync and presence
flows. Do not invent an Escargot-specific HTTP API or assume every MSNP version
behaves identically.

Signal must use a maintained, security-reviewed libsignal-compatible backend.
Signal cryptography must not be reimplemented in this project. The integration
also needs secure identity/session persistence and device-linking support.

All network callbacks must be integrated with libpurple's event loop. Blocking
network operations must not run on the UI thread.

## Build integration

- Autotools: Escargot is part of `libpurple_la_SOURCES` and is registered by
  `purple_core_init()` as a built-in PRPL.
- MinGW: Escargot is part of the libpurple core source list and is registered
  during core initialization.
- `PURPLE_STATIC_PRPL` makes the initializer register a built-in protocol
  rather than exporting a loadable plugin entry point.
- Escargot is excluded from the standalone dynamic protocol subdirectory build
  to avoid registering a second copy with the same protocol ID.
- SIP SIMPLE is likewise excluded from the standalone protocol subdirectory
  build to avoid compiling a second copy.

The account forms are usable for creating and saving profiles. They do not mean
that Escargot or Signal connectivity is already usable.

## Validation checklist

- [x] Escargot builds with the Windows MinGW toolchain (full local build, 2027-01-01).
- [ ] Escargot builds cleanly with Autotools.
- [x] Escargot authenticates and reaches the Notification Server online state against the live service (2027-01-01).
- [ ] Escargot non-empty contact sync, presence changes, outgoing/incoming one-to-one messages, and switchboard behavior are verified.
- [ ] Signal backend is selected, pinned, and supported on each target platform.
- [ ] Signal secondary-device linking and secure state persistence are verified.
- [ ] Signal send/receive, attachments, receipts, and key-change events are tested.
- [ ] Disconnect, reconnect, cancellation, and account removal clean up all network and secret state.
- [ ] Windows build and at least one Linux build pass with the selected backends.
- [ ] Protocol icons are present in installed resources at supported UI sizes.

Until these checks pass, Escargot and Signal must be described as experimental/incomplete and not as usable messaging services.
