# Signal protocol scaffold

**Status: placeholder only — no network support.**

Native C/libpurple 2 PRPL scaffold for PidginU. It registers protocol metadata and intentionally rejects login. It does not authenticate, link devices, send messages, or implement Signal cryptography.

## Backend considerations

A real implementation needs a maintained and security-reviewed Signal client backend compatible with the target platform. Keep cryptographic protocol work inside that backend; do not reimplement Signal's cryptography in this PRPL. The existing `purple-presage` project is useful prior art to evaluate, but its API, licensing, maintenance status, and Windows build requirements must be checked before adoption.

## Implementation checklist

- [ ] Select and audit a maintained Signal backend and its license.
- [ ] Confirm Windows/MinGW compatibility and packaging strategy.
- [ ] Implement secure account linking and credential/key storage.
- [ ] Implement connection lifecycle, reconnect, and device state.
- [ ] Implement direct messages, group messages, receipts, and typing state where supported.
- [ ] Implement attachments without exposing plaintext or keys in logs.
- [ ] Add parser, state-machine, and integration tests.
- [ ] Verify clean shutdown and memory ownership.

## Build files

- `Makefile.am` — Automake/libtool module definition.
- `Makefile.mingw` — Windows MinGW module definition.

Not wired into the default build. See the parent `README.md`.
