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
- **Server:** defaults to `escargot.chat`; can be overridden.
- **Server port:** defaults to `1863`.
- **Use TLS:** saved as an account preference for the eventual transport.

These fields are configuration only at this stage. Login, authentication,
contact synchronization, presence and message transport are not implemented.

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

| Protocol | Native integration | Network implementation |
| --- | --- | --- |
| SIP SIMPLE | Existing `protocols/simple` implementation is compiled into libpurple | Existing SIP SIMPLE implementation |
| Escargot | Built-in PRPL registration and account settings | Not implemented yet |
| Signal | Built-in PRPL registration and account settings | Not implemented yet |

## Backend requirements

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

- Autotools: protocol sources are part of `libpurple_la_SOURCES`.
- MinGW: protocol sources are part of the libpurple core source list.
- `PURPLE_STATIC_PRPL` makes each PRPL initializer register a built-in
  protocol rather than exporting a loadable plugin entry point.
- SIP SIMPLE is excluded from the standalone protocol subdirectory build to
  avoid compiling a second copy.

The account forms are usable for creating and saving profiles. They do not mean
that Escargot or Signal connectivity is already usable.
