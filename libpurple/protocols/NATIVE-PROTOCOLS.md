# PidginU native protocol integration

Escargot, Signal and SIP SIMPLE are registered as built-in libpurple protocol
implementations. Their source files are compiled into `libpurple` and their
initializers are called by `purple_core_init()`; they are not installed as
separate protocol DLLs or shared objects.

## Current implementation state

| Protocol | Native integration | Network implementation |
| --- | --- | --- |
| SIP SIMPLE | Existing `protocols/simple` implementation is compiled into libpurple | Existing SIP SIMPLE implementation |
| Escargot | Built-in PRPL registration | Not implemented yet |
| Signal | Built-in PRPL registration | Not implemented yet |

## Backend requirements

Escargot needs a verified implementation of the currently supported Escargot
server protocol, including authentication, session lifecycle, contact sync,
presence and message transport. Do not assume compatibility with an arbitrary
historical MSN wire protocol without verifying the server version and flow.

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

The native registration layer is an integration milestone, not a claim that
Escargot or Signal connectivity is already usable.
