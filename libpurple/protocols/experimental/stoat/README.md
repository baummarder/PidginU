# Stoat protocol scaffold

**Status: placeholder only — no network support.**

Native libpurple 2 protocol scaffold for Stoat (formerly Revolt).

## Native integration

This is a native C protocol plugin (PRPL) targeting the libpurple 2 API used by PidginU. It is not a Python bridge and does not add a separate chat client.

The current `protocol.c` registers the protocol metadata, provides the minimum icon/status callbacks, and deliberately rejects login with a clear error. It does not open sockets, send credentials, or claim to support the service.

## Implementation plan

Implement Stoat API authentication, WebSocket gateway lifecycle, server/channel mapping, message events, uploads, rate limits, and reconnect/resume behavior. Keep the API base URL configurable and use the official API schema as the source of truth.

## Minimum completion checklist

- [ ] Confirm protocol/API version and document supported server deployments.
- [ ] Implement authentication without logging credentials or access tokens.
- [ ] Implement connection lifecycle, cancellation, timeout, and reconnect handling.
- [ ] Implement direct messages, conversations, buddy identity, and presence where supported.
- [ ] Implement group chats and room discovery where supported.
- [ ] Handle rate limits, server errors, malformed payloads, and offline transitions.
- [ ] Add unit tests for parsing, authentication state, and event mapping.
- [ ] Add integration tests against a controlled test account/server.
- [ ] Verify clean shutdown and memory ownership with GLib tooling.
- [ ] Add Windows MinGW and supported Unix build verification.

## Build files

- `Makefile.am` — Automake/libtool module definition.
- `Makefile.mingw` — Windows MinGW module definition.

These files are intentionally not wired into the default build yet. See the parent `experimental/README.md`.
